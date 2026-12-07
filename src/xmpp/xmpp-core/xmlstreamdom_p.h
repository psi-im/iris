// SPDX-License-Identifier: LGPL-2.1-or-later
#ifndef XMPP_XMLSTREAMDOM_P_H
#define XMPP_XMLSTREAMDOM_P_H

#include <QDomDocument>
#include <QMap>
#include <QXmlStreamReader>

namespace XMPP::XmlStreamDom {

// QDom emits declarations for expanded element and attribute names itself.
// Store only additional bindings, otherwise QDom serializes duplicate xmlns
// attributes. The implicit xml prefix needs no declaration.
inline bool implicitBinding(const QDomElement &element, const QString &prefix)
{
    if (prefix == QLatin1String("xml"))
        return true;
    if (element.prefix() == prefix && !element.namespaceURI().isEmpty())
        return true;
    const auto attributes = element.attributes();
    for (int i = 0; i < attributes.count(); ++i) {
        const auto attr = attributes.item(i).toAttr();
        if (!prefix.isEmpty() && attr.prefix() == prefix && !attr.namespaceURI().isEmpty())
            return true;
    }
    return false;
}

inline QString declarationName(const QString &prefix)
{
    return prefix.isEmpty() ? QStringLiteral("xmlns") : QStringLiteral("xmlns:") + prefix;
}

inline void addDeclaration(QDomElement &element, const QString &prefix, const QString &uri)
{
    const auto name = declarationName(prefix);
    if (!implicitBinding(element, prefix) && !element.hasAttribute(name))
        element.setAttribute(name, uri);
}

inline void addDeclarations(QDomElement &element, const QXmlStreamNamespaceDeclarations &declarations)
{
    for (const auto &binding : declarations)
        addDeclaration(element, binding.prefix().toString(), binding.namespaceUri().toString());
}

// The live stream has historically used local element names in its DOM.
// Standalone XML preserves prefixes, including those used by QName values.
inline QDomElement startElement(QDomDocument &doc, const QXmlStreamReader &reader, bool keepPrefix = true)
{
    const auto name = keepPrefix ? reader.qualifiedName().toString() : reader.name().toString();
    auto element = reader.namespaceUri().isEmpty() ? doc.createElement(name)
        : doc.createElementNS(reader.namespaceUri().toString(), name);
    for (const auto &attr : reader.attributes()) {
        if (attr.namespaceUri().isEmpty())
            element.setAttribute(attr.qualifiedName().toString(), attr.value().toString());
        else
            element.setAttributeNS(attr.namespaceUri().toString(), attr.qualifiedName().toString(), attr.value().toString());
    }
    addDeclarations(element, reader.namespaceDeclarations());
    return element;
}

inline void text(QDomDocument &doc, QDomNode parent, const QXmlStreamReader &reader)
{
    parent.appendChild(doc.createTextNode(reader.text().toString()));
}

// An extension moved out of an envelope (or into one) must retain the
// namespace environment of its original parent, not that of its destination.
inline void inheritNamespaces(const QDomElement &source, QDomElement &target)
{
    QMap<QString, QString> bindings;
    for (auto node = source; !node.isNull(); node = node.parentNode().toElement()) {
        const auto add = [&bindings](const QString &prefix, const QString &uri) {
            if (!bindings.contains(prefix))
                bindings.insert(prefix, uri);
        };
        if (!node.namespaceURI().isEmpty())
            add(node.prefix(), node.namespaceURI());
        const auto attrs = node.attributes();
        for (int i = 0; i < attrs.count(); ++i) {
            const auto attr = attrs.item(i).toAttr();
            const auto name = attr.nodeName();
            if (name == QLatin1String("xmlns"))
                add(QString(), attr.value());
            else if (name.startsWith(QLatin1String("xmlns:")))
                add(name.mid(6), attr.value());
            else if (!attr.prefix().isEmpty() && !attr.namespaceURI().isEmpty())
                add(attr.prefix(), attr.namespaceURI());
        }
    }
    for (auto it = bindings.cbegin(); it != bindings.cend(); ++it)
        addDeclaration(target, it.key(), it.value());
}

// Decrypted documents share the stream token builder. Keep spacing-only
// text on Qt versions predating PreserveSpacingOnlyNodes as well.
inline bool parseDocument(QDomDocument &document, const QByteArray &xml)
{
    QDomDocument result;
    QDomNode current;
    QXmlStreamReader reader(xml);
    while (!reader.atEnd()) {
        switch (reader.readNext()) {
        case QXmlStreamReader::StartElement: {
            const auto element = startElement(result, reader);
            current = current.isNull() ? result.appendChild(element) : current.appendChild(element);
            if (current.isNull()) {
                document.clear();
                return false;
            }
            break;
        }
        case QXmlStreamReader::EndElement:
            current = current.parentNode();
            break;
        case QXmlStreamReader::Characters:
            if (current.isElement())
                text(result, current, reader);
            break;
        case QXmlStreamReader::DTD:
        case QXmlStreamReader::EntityReference:
        case QXmlStreamReader::ProcessingInstruction:
            // RFC 6120 restricted XML.
            document.clear();
            return false;
        default:
            break;
        }
    }
    if (reader.hasError() || result.documentElement().isNull()) {
        document.clear();
        return false;
    }
    document = result;
    return true;
}

} // namespace XMPP::XmlStreamDom
#endif
