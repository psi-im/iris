// SPDX-License-Identifier: LGPL-2.1-or-later
#include "../../src/xmpp/xmpp-core/parser.h"
#include "../../src/xmpp/xmpp-im/xmpp_xmlcommon.h"
#include "../../src/xmpp/xmpp-im/xmpp_sce.h"
#include "fixture.h"
#include <QCoreApplication>
#include <QXmlStreamReader>
using namespace MessageTest;

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QDomDocument     document;
    const QByteArray xml("<?xml version='1.0'?><envelope xmlns='urn:xmpp:sce:1' xmlns:q='urn:example:q'>"
                         "<content><r:rtt xmlns:r='urn:xmpp:rtt:0'><r:t> </r:t><r:t>\t\n</r:t>"
                         "<r:t xml:space='preserve' q:kind='q:value'>&#13;&amp;</r:t></r:rtt></content></envelope>");
    check(XMLHelper::parseDocumentPreservingWhitespace(document, xml), "Cannot parse SCE XML");
    const auto actions = document.elementsByTagNameNS(QStringLiteral("urn:xmpp:rtt:0"), QStringLiteral("t"));
    check(actions.size() == 3 && actions.at(0).toElement().text() == QLatin1String(" "), "Single space lost");
    check(actions.at(1).toElement().text() == QLatin1String("\t\n"), "Whitespace-only action lost");
    check(actions.at(2).toElement().text() == QLatin1String("\r&"), "Character reference changed");
    check(actions.at(2).toElement().attributeNS(QStringLiteral("urn:example:q"), QStringLiteral("kind"))
              == QLatin1String("q:value"),
          "Prefixed attribute changed");
    check(document.documentElement().attribute(QStringLiteral("xmlns:q")) == QLatin1String("urn:example:q"),
          "Namespace declaration needed by a QName value was lost");
    QXmlStreamReader roundtrip(document.toByteArray(-1));
    while (!roundtrip.atEnd())
        roundtrip.readNext();
    check(!roundtrip.hasError(), "Restored DOM serialized invalid XML namespace declarations");
    // The incremental stream route must retain declarations used only by QName
    // attribute values, even when they were declared on the stream root.
    XMPP::Parser parser;
    parser.appendData("<stream:stream xmlns='jabber:client' xmlns:stream='http://etherx.jabber.org/streams' "
                      "xmlns:q='urn:example:q'><message><rtt xmlns='urn:xmpp:rtt:0'><t kind='q:value'> "
                      "</t></rtt></message>");
    check(parser.readNext().type() == XMPP::Parser::Event::DocumentOpen, "Missing stream root");
    const auto stanza = parser.readNext();
    check(stanza.type() == XMPP::Parser::Event::Element, "Missing streamed stanza");
    check(stanza.element().attribute(QStringLiteral("xmlns:q")) == QLatin1String("urn:example:q"),
          "Stream-root QName namespace was lost at stanza boundary");
    const auto streamedText
        = stanza.element().elementsByTagNameNS(QStringLiteral("urn:xmpp:rtt:0"), QStringLiteral("t"));
    check(streamedText.size() == 1 && streamedText.at(0).toElement().text() == QLatin1String(" ")
              && streamedText.at(0).toElement().attribute(QStringLiteral("kind")) == QLatin1String("q:value"),
          "Shared stream builder changed whitespace or QName attribute value");
    // The ordinary stream route must survive explicitly unqualified XML,
    // and no xmlns attribute may be emitted twice by the QDom serializer.
    XMPP::Parser unqualified;
    unqualified.appendData("<stream:stream xmlns='jabber:client' xmlns:stream='http://etherx.jabber.org/streams'>"
                           "<message><unqualified xmlns=''/></message>");
    check(unqualified.readNext().type() == XMPP::Parser::Event::DocumentOpen, "Missing stream open");
    const auto plain = unqualified.readNext();
    check(plain.type() == XMPP::Parser::Event::Element
              && plain.element().firstChildElement().namespaceURI().isEmpty(), "Unqualified child changed");
    QDomDocument copied;
    copied.appendChild(copied.importNode(plain.element(), true));
    QXmlStreamReader serialized(copied.toByteArray(-1));
    while (!serialized.atEnd())
        serialized.readNext();
    check(!serialized.hasError(), "Stream DOM serialized duplicate namespace declarations");

    QDomDocument raw;
    auto rawMessage = raw.createElement(QStringLiteral("message"));
    raw.appendChild(rawMessage);
    rawMessage.setAttribute(QStringLiteral("xmlns:r"), QStringLiteral("urn:xmpp:rtt:0"));
    auto rawRtt = raw.createElement(QStringLiteral("r:rtt"));
    rawMessage.appendChild(rawRtt);
    auto rawText = raw.createElement(QStringLiteral("r:t"));
    rawText.appendChild(raw.createTextNode(QStringLiteral(" ")));
    rawRtt.appendChild(rawText);
    const auto normalized = addCorrectNS(rawMessage);
    check(normalized.firstChildElement().namespaceURI() == QLatin1String("urn:xmpp:rtt:0")
              && normalized.firstChildElement().firstChildElement().namespaceURI() == QLatin1String("urn:xmpp:rtt:0"),
          "Legacy DOM prefix normalization failed");
    QDomDocument normalizedDocument;
    normalizedDocument.appendChild(normalizedDocument.importNode(normalized, true));
    QXmlStreamReader normalizedXml(normalizedDocument.toByteArray(-1));
    while (!normalizedXml.atEnd())
        normalizedXml.readNext();
    check(!normalizedXml.hasError(), "Normalized DOM has duplicate namespace declarations");

    // Namespaces used only in QName values must survive both SCE boundaries,
    // even if an untrusted outer stanza binds the same prefix differently.
    QDomDocument input;
    check(XMLHelper::parseDocumentPreservingWhitespace(input,
              QByteArray("<message xmlns='jabber:client' xmlns:q='urn:trusted'>"
                         "<extension xmlns='urn:example:extension' kind='q:value'/></message>")),
          "Cannot parse SCE namespace fixture");
    const XMPP::StanzaContentEncryption::Profile profile;
    const auto prepared = XMPP::StanzaContentEncryption::prepare(input.documentElement(), profile);
    check(bool(prepared), "SCE prepare failed");
    QDomDocument decoded;
    check(XMLHelper::parseDocumentPreservingWhitespace(decoded, prepared->envelopeBytes()), "Invalid serialized SCE");
    const auto protectedExtension = decoded.elementsByTagNameNS(QStringLiteral("urn:example:extension"),
                                                                QStringLiteral("extension")).at(0).toElement();
    check(protectedExtension.attribute(QStringLiteral("xmlns:q")) == QLatin1String("urn:trusted"),
          "Prepare lost inherited namespace");
    QDomDocument hostile;
    check(XMLHelper::parseDocumentPreservingWhitespace(hostile,
              QByteArray("<message xmlns='jabber:client' xmlns:q='urn:hostile'/>")), "Cannot parse outer fixture");
    QDomDocument envelope;
    check(XMLHelper::parseDocumentPreservingWhitespace(envelope,
              QByteArray("<envelope xmlns='urn:xmpp:sce:1' xmlns:q='urn:trusted'><content>"
                         "<extension xmlns='urn:example:extension' kind='q:value'/></content></envelope>")),
          "Cannot parse inherited envelope namespace");
    const auto restored = XMPP::StanzaContentEncryption::restore(hostile.documentElement(),
                                                                 envelope.documentElement(), profile);
    check(bool(restored), "SCE restore failed");
    const auto extension = restored->documentElement().firstChildElement();
    check(extension.attribute(QStringLiteral("xmlns:q")) == QLatin1String("urn:trusted")
              && extension.attribute(QStringLiteral("kind")) == QLatin1String("q:value"),
          "Restore lost authenticated inherited namespace");
    QXmlStreamReader restoredXml(restored->toByteArray(-1));
    while (!restoredXml.atEnd())
        restoredXml.readNext();
    check(!restoredXml.hasError(), "Restored SCE serialized invalid XML");

    for (const auto &invalid :
         { QByteArray("<a>"), QByteArray("<a/><b/>"), QByteArray("<!DOCTYPE a [<!ENTITY x 'expanded'>]><a>&x;</a>") }) {
        check(!XMLHelper::parseDocumentPreservingWhitespace(document, invalid) && document.documentElement().isNull(),
              "Malformed or restricted XML accepted, or a partial document retained");
    }
    qInfo("PASS: whitespace-preserving SCE XML, namespaces, character references and restricted XML rejection");
}
