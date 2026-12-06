// SPDX-License-Identifier: LGPL-2.1-or-later
#ifndef XMPP_RTT_XML_P_H
#define XMPP_RTT_XML_P_H
#include "xmpp_rtt.h"
#include <QDomDocument>
#include <QString>
namespace XMPP::Rtt {
QString               xmlNamespace();
QString               serialize(const QDomDocument &document);
bool                  parseDocument(const QString &xml, QDomDocument &document);
QString               eventName(Event event);
Event                 parseEvent(const QString &event);
QDomElement           toXml(QDomDocument &document, const Packet &packet);
std::optional<Packet> fromXml(const QDomElement &root);
}
#endif
