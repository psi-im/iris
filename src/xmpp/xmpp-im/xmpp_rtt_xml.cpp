// SPDX-License-Identifier: LGPL-2.1-or-later
#include "../xmpp-core/xmlstreamdom_p.h"
#include "xmpp_rtt_xml_p.h"
#include <limits>

namespace XMPP::Rtt {
QString xmlNamespace() { return QStringLiteral("urn:xmpp:rtt:0"); }
QString serialize(const QDomDocument &document)
{
    // XML parsers normalize literal CR / CRLF. QDom's serializer leaves CR
    // literal, so use character references to preserve transmitted code points.
    return document.toString(-1).replace(QLatin1Char('\r'), QStringLiteral("&#13;"));
}
// Qt 5 / Qt 6.4 QDomDocument::setContent drops whitespace-only text nodes.
// Use the shared Iris token builder, including its restricted-XML checks,
// on every supported version rather than maintaining a separate RTT parser.
bool parseDocument(const QString &xml, QDomDocument &document)
{
    return XmlStreamDom::parseDocument(document, xml.toUtf8(), 131072, 32, 16384);
}
std::u32string codePoints(const QString &text)
{
    const auto points = text.toUcs4();
    return std::u32string(points.begin(), points.end());
}
QString qString(const std::u32string &text)
{
    // Avoid the changed uint/char32_t overload of fromUcs4 across Qt 5 / Qt 6.
    QString result;
    for (const auto point : text) {
        if (point <= 0xffff)
            result.append(QChar(static_cast<ushort>(point)));
        else {
            result.append(QChar(QChar::highSurrogate(static_cast<uint>(point))));
            result.append(QChar(QChar::lowSurrogate(static_cast<uint>(point))));
        }
    }
    return result;
}
QString eventName(Event event)
{
    switch (event) {
    case Event::New:
        return QStringLiteral("new");
    case Event::Reset:
        return QStringLiteral("reset");
    case Event::Edit:
        return QStringLiteral("edit");
    case Event::Init:
        return QStringLiteral("init");
    case Event::Cancel:
        return QStringLiteral("cancel");
    default:
        return {};
    }
}
Event parseEvent(const QString &event)
{
    if (event.isEmpty() || event == QLatin1String("edit"))
        return Event::Edit;
    if (event == QLatin1String("new"))
        return Event::New;
    if (event == QLatin1String("reset"))
        return Event::Reset;
    if (event == QLatin1String("init"))
        return Event::Init;
    if (event == QLatin1String("cancel"))
        return Event::Cancel;
    return Event::Unknown;
}
QDomElement toXml(QDomDocument &document, const Packet &packet)
{
    auto root = document.createElementNS(xmlNamespace(), QStringLiteral("rtt"));
    root.setAttribute(QStringLiteral("seq"), QString::number(packet.sequence));
    if (!packet.id.empty())
        root.setAttribute(QStringLiteral("id"), qString(packet.id));
    if (packet.event != Event::Edit)
        root.setAttribute(QStringLiteral("event"), eventName(packet.event));
    for (const auto &action : packet.actions) {
        const auto tag   = action.kind == Kind::Insert ? "t" : (action.kind == Kind::Erase ? "e" : "w");
        auto       child = document.createElementNS(xmlNamespace(), QLatin1String(tag));
        if (action.position)
            child.setAttribute(QStringLiteral("p"), QString::number(*action.position));
        if (action.kind == Kind::Insert)
            child.appendChild(document.createTextNode(qString(action.text)));
        else
            child.setAttribute(QStringLiteral("n"), QString::number(action.count));
        root.appendChild(child);
    }
    return root;
}
// Numeric overflow is clipped by sign. Non-numeric attributes are malformed.
bool integer(const QString &value, std::int64_t &result)
{
    if (value.isEmpty())
        return false;
    int start = (value.at(0) == QLatin1Char('-') || value.at(0) == QLatin1Char('+')) ? 1 : 0;
    if (start == value.size())
        return false;
    for (int i = start; i < value.size(); ++i)
        if (value.at(i) < QLatin1Char('0') || value.at(i) > QLatin1Char('9'))
            return false;
    bool ok = false;
    result  = value.toLongLong(&ok);
    if (!ok)
        result = value.startsWith(QLatin1Char('-')) ? std::numeric_limits<std::int64_t>::min()
                                                    : std::numeric_limits<std::int64_t>::max();
    return true;
}
std::optional<Packet> fromXml(const QDomElement &root)
{
    if (root.namespaceURI() != xmlNamespace()
        || (root.localName().isEmpty() ? root.tagName() : root.localName()) != QLatin1String("rtt"))
        return {};
    Packet packet;
    packet.id    = codePoints(root.attribute(QStringLiteral("id")));
    packet.event = parseEvent(root.attribute(QStringLiteral("event")));
    if (packet.event == Event::Unknown)
        return packet;
    // seq is ignored for control events (XEP-0301 4.3). Some independent
    // clients omit it there. Remain strict for every text-changing event.
    if (packet.event != Event::Init && packet.event != Event::Cancel) {
        bool       ok       = false;
        const auto sequence = root.attribute(QStringLiteral("seq")).toULongLong(&ok);
        if (!ok || sequence > MaxSequence)
            return {};
        packet.sequence = static_cast<std::uint32_t>(sequence);
    }
    for (auto child = root.firstChildElement(); !child.isNull(); child = child.nextSiblingElement()) {
        if (child.namespaceURI() != xmlNamespace())
            continue;
        Action action;
        if (child.localName() == QLatin1String("t"))
            action.kind = Kind::Insert;
        else if (child.localName() == QLatin1String("e"))
            action.kind = Kind::Erase;
        else if (child.localName() == QLatin1String("w"))
            action.kind = Kind::Wait;
        else
            continue;
        if (packet.actions.size() >= MaxActions)
            return {};
        if (child.hasAttribute(QStringLiteral("p"))) {
            std::int64_t position;
            if (!integer(child.attribute(QStringLiteral("p")), position))
                return {};
            action.position = position;
        }
        if (child.hasAttribute(QStringLiteral("n")) && !integer(child.attribute(QStringLiteral("n")), action.count))
            return {};
        if (action.kind == Kind::Insert) {
            if (child.text().size() > static_cast<int>(MaxText * 2))
                return {};
            action.text = codePoints(child.text());
        }
        packet.actions.push_back(std::move(action));
    }
    if ((packet.event == Event::Init || packet.event == Event::Cancel) && !root.firstChildElement().isNull())
        return {};
    return packet;
}
} // namespace XMPP::Rtt
