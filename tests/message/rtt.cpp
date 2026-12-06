// SPDX-License-Identifier: LGPL-2.1-or-later
#include "fixture.h"
#include <iris/xmpp_message.h>
#include "../../src/xmpp/xmpp-core/parser.h"
#include <QCoreApplication>
#include <QtCrypto>
using namespace XMPP;
using namespace MessageTest;
int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QCA::Initializer qca;
    Endpoint endpoint;
    const auto parse = [&](const QString &content) {
        Parser parser;
        parser.appendData((QStringLiteral("<stream:stream xmlns='jabber:client' xmlns:stream='http://etherx.jabber.org/streams'>")
            + QStringLiteral("<message from='bob@example.test/desktop' type='chat'>") + content + QStringLiteral("</message>")).toUtf8());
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
    check(message.rttPayload().firstChildElement().text() == QStringLiteral(" "), "Iris dropped RTT whitespace");
    check(message.toStanza(&endpoint.stream).element().elementsByTagNameNS(QStringLiteral("urn:xmpp:rtt:0"), QStringLiteral("rtt")).size() == 1,
          "RTT serialization lost payload");
    check(parse(payload + payload).rttPayload().isNull(), "Multiple RTT elements accepted");
    check(parse(QStringLiteral("<rtt xmlns='foreign' seq='1'/>" )).rttPayload().isNull(), "Wrong namespace accepted");
    check(parse(QStringLiteral("<body/>" )).hasBody(), "Explicit empty body was lost");
    auto copy = message;
    check(copy == message, "Message must retain Iris explicit-sharing semantics");
    auto supplied = message.rttPayload();
    copy.setRttPayload(supplied);
    supplied.setAttribute(QStringLiteral("seq"), QStringLiteral("99"));
    check(message.rttPayload().attribute(QStringLiteral("seq")) == QStringLiteral("7"), "Setter retained mutable caller DOM");
    auto edited = message.rttPayload(); edited.setAttribute(QStringLiteral("seq"), QStringLiteral("99"));
    check(message.rttPayload().attribute(QStringLiteral("seq")) == QStringLiteral("7"), "Caller mutated Message payload");
    copy.setRttPayload(QDomElement());
    check(copy.rttPayload().isNull() && message.rttPayload().isNull(), "RTT setter changed Iris Message sharing semantics");
}
