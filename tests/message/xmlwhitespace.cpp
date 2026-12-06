// SPDX-License-Identifier: LGPL-2.1-or-later
#include "fixture.h"
#include "../../src/xmpp/xmpp-im/xmpp_xmlcommon.h"
#include <QXmlStreamReader>
#include <QCoreApplication>
using namespace MessageTest;

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QDomDocument document;
    const QByteArray xml("<?xml version='1.0'?><envelope xmlns='urn:xmpp:sce:1' xmlns:q='urn:example:q'>"
        "<content><r:rtt xmlns:r='urn:xmpp:rtt:0'><r:t> </r:t><r:t>\t\n</r:t>"
        "<r:t xml:space='preserve' q:kind='q:value'>&#13;&amp;</r:t></r:rtt></content></envelope>");
    check(XMLHelper::parseDocumentPreservingWhitespace(document, xml), "Cannot parse SCE XML");
    const auto actions = document.elementsByTagNameNS(QStringLiteral("urn:xmpp:rtt:0"), QStringLiteral("t"));
    check(actions.size() == 3 && actions.at(0).toElement().text() == QLatin1String(" "), "Single space lost");
    check(actions.at(1).toElement().text() == QLatin1String("\t\n"), "Whitespace-only action lost");
    check(actions.at(2).toElement().text() == QLatin1String("\r&"), "Character reference changed");
    check(actions.at(2).toElement().attributeNS(QStringLiteral("urn:example:q"), QStringLiteral("kind"))
              == QLatin1String("q:value"), "Prefixed attribute changed");
    check(document.documentElement().attribute(QStringLiteral("xmlns:q")) == QLatin1String("urn:example:q"),
          "Namespace declaration needed by a QName value was lost");
    QXmlStreamReader roundtrip(document.toByteArray(-1));
    while (!roundtrip.atEnd()) roundtrip.readNext();
    check(!roundtrip.hasError(), "Restored DOM serialized invalid XML namespace declarations");
    for (const auto &invalid : { QByteArray("<a>"), QByteArray("<a/><b/>"),
             QByteArray("<!DOCTYPE a [<!ENTITY x 'expanded'>]><a>&x;</a>") }) {
        check(!XMLHelper::parseDocumentPreservingWhitespace(document, invalid) && document.documentElement().isNull(),
              "Malformed or restricted XML accepted, or a partial document retained");
    }
    qInfo("PASS: whitespace-preserving SCE XML, namespaces, character references and restricted XML rejection");
}
