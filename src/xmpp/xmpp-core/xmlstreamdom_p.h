// SPDX-License-Identifier: LGPL-2.1-or-later
#ifndef XMPP_XMLSTREAMDOM_P_H
#define XMPP_XMLSTREAMDOM_P_H
#include <QDomDocument>
#include <QXmlStreamReader>

namespace XMPP::XmlStreamDom {
// Shared by the incremental XMPP stream reader and decrypted XML documents.
// Keep declarations as well as expanded names: QName attribute values may use
// a prefix that does not occur in any element or attribute name.
inline QDomElement startElement(QDomDocument &document, const QXmlStreamReader &reader, bool keepPrefix = true)
{
    const auto name    = keepPrefix ? reader.qualifiedName().toString() : reader.name().toString();
    auto       element = reader.namespaceUri().isEmpty() ? document.createElement(name)
                                                         : document.createElementNS(reader.namespaceUri().toString(), name);
    for (const auto &ns : reader.namespaceDeclarations()) {
        const auto declarationName
            = ns.prefix().isEmpty() ? QStringLiteral("xmlns") : QStringLiteral("xmlns:") + ns.prefix().toString();
        element.setAttribute(declarationName, ns.namespaceUri().toString());
    }
    for (const auto &attribute : reader.attributes()) {
        if (attribute.namespaceUri().isEmpty())
            element.setAttribute(attribute.qualifiedName().toString(), attribute.value().toString());
        else
            element.setAttributeNS(attribute.namespaceUri().toString(), attribute.qualifiedName().toString(),
                                   attribute.value().toString());
    }
    return element;
}
inline void text(QDomDocument &document, QDomNode parent, const QXmlStreamReader &reader)
{
    parent.appendChild(document.createTextNode(reader.text().toString()));
}
inline bool parseDocument(QDomDocument &document, const QByteArray &xml, int maxBytes = 0, int maxDepth = 0,
                          int maxNodes = 0)
{
    // QDomDocument before Qt 6.5 has no PreserveSpacingOnlyNodes option.
    // Read stream tokens on every supported version so whitespace and restricted
    // XML validation behave identically, including on Qt 5 and Qt 6.4.
    document.clear();
    if (maxBytes > 0 && xml.size() > maxBytes)
        return false;
    QXmlStreamReader reader(xml);
    QDomNode         current;
    int              depth = 0, nodes = 0;
    while (!reader.atEnd()) {
        const auto token = reader.readNext();
        if ((maxNodes > 0 && ++nodes > maxNodes) || token == QXmlStreamReader::DTD
            || token == QXmlStreamReader::EntityReference) {
            document.clear();
            return false;
        }
        if (token == QXmlStreamReader::StartElement) {
            if (maxDepth > 0 && ++depth > maxDepth) {
                document.clear();
                return false;
            }
            const auto element = startElement(document, reader);
            current            = current.isNull() ? document.appendChild(element) : current.appendChild(element);
            if (current.isNull()) {
                document.clear();
                return false;
            }
        } else if (token == QXmlStreamReader::EndElement) {
            if (maxDepth > 0)
                --depth;
            current = current.parentNode();
        } else if (token == QXmlStreamReader::Characters && !current.isNull() && !current.isDocument()) {
            text(document, current, reader);
        } else if (token == QXmlStreamReader::Comment) {
            const auto node = document.createComment(reader.text().toString());
            if (current.isNull())
                document.appendChild(node);
            else
                current.appendChild(node);
        } else if (token == QXmlStreamReader::ProcessingInstruction) {
            const auto node = document.createProcessingInstruction(reader.processingInstructionTarget().toString(),
                                                                   reader.processingInstructionData().toString());
            if (current.isNull())
                document.appendChild(node);
            else
                current.appendChild(node);
        }
    }
    if (reader.hasError() || document.documentElement().isNull()) {
        document.clear();
        return false;
    }
    return true;
}

}
#endif
