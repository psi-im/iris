// SPDX-License-Identifier: LGPL-2.1-or-later
#pragma once
#include <QByteArray>
#include <QString>

namespace XMPP::OmemoLabel {
// Signal serializes the EC identity as a key pair and prefixes its public key with 0x05.
QByteArray signSignalLabel(const QByteArray &pair, const QString &label);
bool       verifySignalLabel(const QByteArray &identity, const QString &label, const QByteArray &signature);
}
