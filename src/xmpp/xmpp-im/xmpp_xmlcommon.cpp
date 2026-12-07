/*
 * xmlcommon.cpp - helper functions for dealing with XML
 * Copyright (C) 2001-2002  Justin Karneges
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with this library.  If not, see <https://www.gnu.org/licenses/>.
 *
 */

#include "xmpp_xmlcommon.h"
#include "../xmpp-core/xmlstreamdom_p.h"

#include "xmpp_stanza.h"

#include <QColor>
#include <QDateTime>
#include <QLocale>
#include <QRect>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QXmlStreamReader>

bool XMLHelper::parseDocumentPreservingWhitespace(QDomDocument &document, const QByteArray &xml)
{
    return XMPP::XmlStreamDom::parseDocument(document, xml);
}

void XMLHelper::inheritNamespaces(const QDomElement &source, QDomElement &target)
{
    XMPP::XmlStreamDom::inheritNamespaces(source, target);
}

//----------------------------------------------------------------------------
// XDomNodeList
//----------------------------------------------------------------------------
XDomNodeList::XDomNodeList() { }

XDomNodeList::XDomNodeList(const XDomNodeList &from) : list(from.list) { }

XDomNodeList::XDomNodeList(const QDomNodeList &from)
{
    for (int n = 0; n < from.count(); ++n)
        list += from.item(n);
}

XDomNodeList::~XDomNodeList() { }

XDomNodeList &XDomNodeList::operator=(const XDomNodeList &from)
{
    list = from.list;
    return *this;
}

bool XDomNodeList::isEmpty() const { return list.isEmpty(); }

QDomNode XDomNodeList::item(int index) const { return list.value(index); }

uint XDomNodeList::length() const { return (uint)list.count(); }

bool XDomNodeList::operator==(const XDomNodeList &a) const { return (list == a.list); }

void XDomNodeList::append(const QDomNode &i) { list += i; }

// YYYYMMDDThh:mm:ss
QDateTime stamp2TS(const QString &ts)
{
    if (ts.length() != 17)
        return QDateTime();

    int year  = QStringView { ts }.mid(0, 4).toInt();
    int month = QStringView { ts }.mid(4, 2).toInt();
    int day   = QStringView { ts }.mid(6, 2).toInt();

    int hour = QStringView { ts }.mid(9, 2).toInt();
    int min  = QStringView { ts }.mid(12, 2).toInt();
    int sec  = QStringView { ts }.mid(15, 2).toInt();

    QDate xd;
    xd.setDate(year, month, day);
    if (!xd.isValid())
        return QDateTime();

    QTime xt;
    xt.setHMS(hour, min, sec);
    if (!xt.isValid())
        return QDateTime();

    return QDateTime(xd, xt);
}

bool stamp2TS(const QString &ts, QDateTime *d)
{
    QDateTime dateTime = stamp2TS(ts);
    if (dateTime.isNull())
        return false;

    *d = dateTime;

    return true;
}

QString TS2stamp(const QDateTime &d)
{
    QString str = QString::asprintf("%04d%02d%02dT%02d:%02d:%02d", d.date().year(), d.date().month(), d.date().day(),
                                    d.time().hour(), d.time().minute(), d.time().second());

    return str;
}

QDomElement textTag(QDomDocument *doc, const QString &name, const QString &content)
{
    QDomElement tag  = doc->createElement(name);
    QDomText    text = doc->createTextNode(content);
    tag.appendChild(text);

    return tag;
}

QDomElement textTagNS(QDomDocument *doc, const QString &ns, const QString &name, const QString &content)
{
    QDomElement tag  = doc->createElementNS(ns, name);
    QDomText    text = doc->createTextNode(content);
    tag.appendChild(text);

    return tag;
}

QString tagContent(const QDomElement &e)
{
    // look for some tag content
    for (QDomNode n = e.firstChild(); !n.isNull(); n = n.nextSibling()) {
        QDomText i = n.toText();
        if (i.isNull())
            continue;
        return i.data();
    }

    return "";
}

bool isElementNS(const QDomElement &e, const QString &nsURI, const QString &localName)
{
    return !e.isNull() && e.namespaceURI() == nsURI && e.localName() == localName;
}

/**
 * \brief obtain direct child elements of a certain kind.  unlike
 *        elementsByTagNameNS, this function does not descend beyond the first
 *        level of children.
 * \param e parent element
 * \param nsURI namespace of the elements to find
 * \param localName local name of the elements to find
 * \return the node list of found elements (empty list if none are found)
 */
XDomNodeList childElementsByTagNameNS(const QDomElement &e, const QString &nsURI, const QString &localName)
{
    XDomNodeList out;
    for (QDomNode n = e.firstChild(); !n.isNull(); n = n.nextSibling()) {
        if (!n.isElement())
            continue;
        QDomElement i = n.toElement();
        if (isElementNS(i, nsURI, localName))
            out.append(i);
    }
    return out;
}

QDomElement firstChildElementByLocalName(const QDomElement &parent, const QString &localName)
{
    for (auto child = parent.firstChildElement(); !child.isNull(); child = child.nextSiblingElement()) {
        const auto name
            = child.localName().isEmpty() ? child.tagName().section(QLatin1Char(':'), -1) : child.localName();
        if (name == localName)
            return child;
    }
    return {};
}

/**
 * \brief create a new IQ stanza
 * \param doc
 * \param type
 * \param to destination jid
 * \param id stanza id
 * \return the created stanza
 */
QDomElement createIQ(QDomDocument *doc, const QString &type, const QString &to, const QString &id)
{
    QDomElement iq = doc->createElement("iq");
    if (!type.isEmpty())
        iq.setAttribute("type", type);
    if (!to.isEmpty())
        iq.setAttribute("to", to);
    if (!id.isEmpty())
        iq.setAttribute("id", id);

    return iq;
}

/** \brief returns direct child element named "query"
 * \return the element (or a null QDomElemnt if not found)
 */
QDomElement queryTag(const QDomElement &e) { return e.firstChildElement("query"); }

QString queryNS(const QDomElement &e) { return e.firstChildElement("query").namespaceURI(); }

/**
    \brief Extracts the error code and description from the stanza element.

    This function finds the error element in the given stanza element \a e.

    You need to provide the base namespace of the stream to which this stanza belongs to
    (probably by using stream.baseNS() function).

    The error description is either error text extracted from XML
    or - if no text is found - the error name and description (separated by '\n') taken from RFC-3920
    or - if the error is not defined in the RFC - the empty string.

    Note: This function uses the Stanza::Error class,
    so it may guess missing values as defined in XEP-0086.

    \param e      the element representing stanza
    \param baseNS the base namespace of the stream
    \param code   if not NULL, will be filled with numeric error code
    \param str    if not NULL, will be filled with human readable error description
*/

void getErrorFromElement(const QDomElement &e, const QString &baseNS, int *code, QString *str)
{
    QDomElement tag = e.firstChildElement("error");
    if (tag.isNull())
        return;

    XMPP::Stanza::Error err;
    err.fromXml(tag, baseNS);

    if (code)
        *code = err.code();
    if (str)
        *str = err.toString();
}

QString XMLHelper::elementNamespace(const QDomElement &element)
{
    if (!element.namespaceURI().isEmpty())
        return element.namespaceURI();

    const auto name = element.tagName();
    const auto prefix = name.contains(QLatin1Char(':')) ? name.section(QLatin1Char(':'), 0, 0) : QString();
    if (prefix == QLatin1String("xml"))
        return QStringLiteral("http://www.w3.org/XML/1998/namespace");
    const auto declaration = XMPP::XmlStreamDom::declarationName(prefix);
    for (auto node = element; !node.isNull(); node = node.parentNode().toElement()) {
        if (node.hasAttribute(declaration))
            return node.attribute(declaration);
        if (node.prefix() == prefix && !node.namespaceURI().isEmpty())
            return node.namespaceURI();
        const auto attrs = node.attributes();
        for (int i = 0; !prefix.isEmpty() && i < attrs.count(); ++i) {
            const auto attr = attrs.item(i).toAttr();
            if (attr.prefix() == prefix && !attr.namespaceURI().isEmpty())
                return attr.namespaceURI();
        }
    }
    // Historically Iris permits unqualified constructed message/IQ elements.
    return prefix.isEmpty() ? QStringLiteral("jabber:client") : QString();
}

QDomElement addCorrectNS(const QDomElement &e)
{
    auto doc = e.ownerDocument();
    const auto ns = XMLHelper::elementNamespace(e);
    auto result = ns.isEmpty() ? doc.createElement(e.tagName()) : doc.createElementNS(ns, e.tagName());

    const auto attrs = e.attributes();
    for (int i = 0; i < attrs.count(); ++i) {
        const auto attr = attrs.item(i).toAttr();
        const auto name = attr.nodeName();
        if (name == QLatin1String("xmlns") || name.startsWith(QLatin1String("xmlns:")))
            continue;
        if (attr.namespaceURI().isEmpty())
            result.setAttribute(name, attr.value());
        else
            result.setAttributeNS(attr.namespaceURI(), name, attr.value());
    }
    // Preserve explicit declarations not emitted by QDom, including a
    // default namespace undeclaration on an unqualified child.
    for (int i = 0; i < attrs.count(); ++i) {
        const auto attr = attrs.item(i).toAttr();
        const auto name = attr.nodeName();
        if (name == QLatin1String("xmlns"))
            XMPP::XmlStreamDom::addDeclaration(result, QString(), attr.value());
        else if (name.startsWith(QLatin1String("xmlns:")))
            XMPP::XmlStreamDom::addDeclaration(result, name.mid(6), attr.value());
    }
    for (auto child = e.firstChild(); !child.isNull(); child = child.nextSibling())
        result.appendChild(child.isElement() ? QDomNode(addCorrectNS(child.toElement())) : child.cloneNode());
    return result;
}

//----------------------------------------------------------------------------
// XMLHelper
//----------------------------------------------------------------------------
namespace XMLHelper {
QDomElement emptyTag(QDomDocument *doc, const QString &name)
{
    QDomElement tag = doc->createElement(name);

    return tag;
}

QDomElement emptyTagNS(QDomDocument *doc, const QString &ns, const QString &name)
{
    return doc->createElementNS(ns, name);
}

bool hasSubTag(const QDomElement &e, const QString &name) { return !e.firstChildElement(name).isNull(); }

QString subTagText(const QDomElement &e, const QString &name)
{
    QDomElement i = e.firstChildElement(name);
    if (!i.isNull())
        return i.text();
    return QString();
}

QDomElement textTag(QDomDocument &doc, const QString &name, const QString &content)
{
    QDomElement tag  = doc.createElement(name);
    QDomText    text = doc.createTextNode(content);
    tag.appendChild(text);

    return tag;
}

QDomElement textTag(QDomDocument &doc, const QString &name, qint64 content)
{
    QDomElement tag  = doc.createElement(name);
    QDomText    text = doc.createTextNode(QString::number(content));
    tag.appendChild(text);

    return tag;
}

QDomElement textTag(QDomDocument &doc, const QString &name, bool content)
{
    QDomElement tag  = doc.createElement(name);
    QDomText    text = doc.createTextNode(content ? "true" : "false");
    tag.appendChild(text);

    return tag;
}

QDomElement textTag(QDomDocument &doc, const QString &name, QSize &s)
{
    QString str = QString::asprintf("%d,%d", s.width(), s.height());

    QDomElement tag  = doc.createElement(name);
    QDomText    text = doc.createTextNode(str);
    tag.appendChild(text);

    return tag;
}

QDomElement textTag(QDomDocument &doc, const QString &name, QRect &r)
{
    QString str = QString::asprintf("%d,%d,%d,%d", r.x(), r.y(), r.width(), r.height());

    QDomElement tag  = doc.createElement(name);
    QDomText    text = doc.createTextNode(str);
    tag.appendChild(text);

    return tag;
}

QDomElement stringListToXml(QDomDocument &doc, const QString &name, const QStringList &l)
{
    QDomElement tag = doc.createElement(name);
    for (const auto &it : l)
        tag.appendChild(textTag(doc, "item", it));

    return tag;
}

/*QString tagContent(const QDomElement &e)
{
    // look for some tag content
    for(QDomNode n = e.firstChild(); !n.isNull(); n = n.nextSibling()) {
        QDomText i = n.toText();
        if(i.isNull())
            continue;
        return i.data();
    }

    return "";
}*/

/*QDomElement findSubTag(const QDomElement &e, const QString &name, bool *found)
{
    if(found)
        *found = FALSE;

    for(QDomNode n = e.firstChild(); !n.isNull(); n = n.nextSibling()) {
        QDomElement i = n.toElement();
        if(i.isNull())
            continue;
        if(i.tagName() == name) {
            if(found)
                *found = TRUE;
            return i;
        }
    }

    QDomElement tmp;
    return tmp;
}*/

void readEntry(const QDomElement &e, const QString &name, QString *v)
{
    QDomElement tag = e.firstChildElement(name);
    if (tag.isNull())
        return;
    *v = tagContent(tag);
}

void readNumEntry(const QDomElement &e, const QString &name, int *v)
{
    QDomElement tag = e.firstChildElement(name);
    if (tag.isNull())
        return;
    *v = tagContent(tag).toInt();
}

void readBoolEntry(const QDomElement &e, const QString &name, bool *v)
{
    QDomElement tag = e.firstChildElement(name);
    if (tag.isNull())
        return;
    *v = tagContent(tag) == "true";
}

void readSizeEntry(const QDomElement &e, const QString &name, QSize *v)
{
    QDomElement tag = e.firstChildElement(name);
    if (tag.isNull())
        return;
    QStringList list = tagContent(tag).split(',');
    if (list.count() != 2)
        return;
    QSize s;
    s.setWidth(list[0].toInt());
    s.setHeight(list[1].toInt());
    *v = s;
}

void readRectEntry(const QDomElement &e, const QString &name, QRect *v)
{
    QDomElement tag = e.firstChildElement(name);
    if (tag.isNull())
        return;
    QStringList list = tagContent(tag).split(',');
    if (list.count() != 4)
        return;
    QRect r;
    r.setX(list[0].toInt());
    r.setY(list[1].toInt());
    r.setWidth(list[2].toInt());
    r.setHeight(list[3].toInt());
    *v = r;
}

void readColorEntry(const QDomElement &e, const QString &name, QColor *v)
{
    QDomElement tag = e.firstChildElement(name);
    if (tag.isNull())
        return;
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    QColor c;
    c.setNamedColor(tagContent(tag));
#else
    auto c = QColor::fromString(tagContent(tag));
#endif
    if (c.isValid())
        *v = c;
}

void xmlToStringList(const QDomElement &e, const QString &name, QStringList *v)
{
    QDomElement tag = e.firstChildElement(name);
    if (tag.isNull())
        return;
    QStringList list;
    for (QDomNode n = tag.firstChild(); !n.isNull(); n = n.nextSibling()) {
        QDomElement i = n.toElement();
        if (i.isNull())
            continue;
        if (i.tagName() == "item")
            list += tagContent(i);
    }
    *v = list;
}

void setBoolAttribute(QDomElement e, const QString &name, bool b) { e.setAttribute(name, b ? "true" : "false"); }

void readBoolAttribute(QDomElement e, const QString &name, bool *v)
{
    if (e.hasAttribute(name)) {
        QString s = e.attribute(name);
        *v        = s == "true";
    }
}

QString sanitizedLang(const QString &lang)
{
    if (!lang.isEmpty()) {
        QLocale l(lang);
        if (l != QLocale::c())
            return l.bcp47Name();
    }
    return QString();
}

void setTagText(QDomElement &e, const QString &text) { e.appendChild(e.ownerDocument().createTextNode(text)); }

QDomElement textTagNS(QDomDocument *doc, const QString &ns, const QString &name, const QString &content)
{
    return ::textTagNS(doc, ns, name, content);
}

QDomElement textTagNS(QDomDocument *doc, const QString &ns, const QString &name, const QByteArray &content)
{
    return ::textTagNS(doc, ns, name, QString::fromLatin1(content.toBase64()));
}

} // namespace XMLHelper
