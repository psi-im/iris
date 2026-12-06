// SPDX-License-Identifier: LGPL-2.1-or-later
#include "../../src/xmpp/xmpp-core/parser.h"
#include "fixture.h"
#include <QCoreApplication>
#include <QtCrypto>
#include <iris/xmpp_message.h>
using namespace XMPP;
using namespace MessageTest;
int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QCA::Initializer qca;
    Endpoint         endpoint;
    const auto       parse = [&](const QString &content) {
        Parser parser;
        parser.appendData(
            (QStringLiteral("<stream:stream xmlns='jabber:client' xmlns:stream='http://etherx.jabber.org/streams'>")
             + QStringLiteral("<message from='bob@example.test/desktop' type='chat'>") + content
             + QStringLiteral("</message>"))
                .toUtf8());
        check(parser.readNext().type() == Parser::Event::DocumentOpen, "Missing stream open");
        const auto event = parser.readNext();
        check(!event.isNull() && event.type() == Parser::Event::Element, "Missing message stanza");
        Message message;
        check(message.fromStanza(endpoint.stream.createStanza(event.element())), "RTT Message parsing failed");
        return message;
    };
    const auto payload = QStringLiteral("<r:rtt xmlns:r='urn:xmpp:rtt:0' event='new' seq='7'><r:t> </r:t></r:rtt>");
    const auto message = parse(payload);
    check(!message.hasBody(), "RTT draft is not a body");
    check(message.rtt() && message.rtt()->actions.at(0).text == U" ",
          "Iris dropped RTT whitespace or retained source DOM");
    const auto serialized = message.toStanza(&endpoint.stream);
    check(serialized.element().elementsByTagNameNS(QStringLiteral("urn:xmpp:rtt:0"), QStringLiteral("rtt")).size() == 1,
          "RTT serialization depended on destroyed parser, event and source stanza");
    check(!parse(payload + payload).rtt(), "Multiple RTT elements accepted");
    check(!parse(QStringLiteral("<rtt xmlns='foreign' seq='1'/>")).rtt(), "Wrong namespace accepted");
    check(parse(QStringLiteral("<body/>")).hasBody(), "Explicit empty body was lost");
    Message independent;
    {
        QDomDocument source;
        check(source.setContent(QStringLiteral("<message xmlns='jabber:client'><rtt xmlns='urn:xmpp:rtt:0' event='new' "
                                               "seq='12'><t>owned</t></rtt></message>"),
                                true),
              "Cannot construct ownership fixture");
        auto sourceStanza = Stanza::fromXml(source.documentElement());
        check(independent.fromStanza(sourceStanza), "Cannot parse scoped source stanza");
    }
    check(independent.rtt() && independent.rtt()->actions.at(0).text == U"owned",
          "RTT referenced a destroyed document or stanza");
    check(!independent.toStanza(&endpoint.stream).isNull(), "Cannot serialize after source document destruction");
    auto copy     = message;
    auto supplied = *message.rtt();
    copy.setRtt(supplied.event, supplied.sequence, supplied.actions, supplied.id);
    supplied.actions.at(0).text = U"mutated";
    auto edited                 = *message.rtt();
    edited.sequence             = 99;
    check(message.rtt()->sequence == 7 && message.rtt()->actions.at(0).text == U" ", "Caller mutated Message value");
    copy.clearRtt();
    check(!copy.rtt() && !message.rtt(), "RTT setter changed Iris explicit-sharing semantics");
    Message generated;
    generated.setRtt(Rtt::Event::New, 42,
                     { { Rtt::Kind::Insert, U"A\U0001f600B", {}, 1 }, { Rtt::Kind::Wait, {}, {}, 200 } }, U"optional");
    check(generated.rtt() && generated.rtt()->sequence == 42 && generated.rtt()->id == U"optional", "Typed API failed");
    generated.setRtt(Rtt::Event::New, Rtt::MaxSequence + 1, {});
    check(!generated.rtt(), "Invalid sequence accepted by typed API");
}
