/*
 * jignle-nstransportslist.h - Simple transport selector based on sorted namespaces list
 * Copyright (C) 2020  Sergey Ilinykh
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

#ifndef JINGLENSTRANSPORTSLIST_H
#define JINGLENSTRANSPORTSLIST_H

#include <iris/xmpp-im/jingle-transport.h>

#include <iris/xmpp-im/xmpp_features.h>

namespace XMPP { namespace Jingle {

    class Session;
    class NSTransportsList : public TransportSelector {
    public:
        NSTransportsList(Session *session, const QStringList &transports);
        NSTransportsList(Session *session, const QList<TransportProfile> &profiles);

        QPointer<Transport> getNextTransport() override;
        QPointer<Transport> getAlikeTransport(QPointer<Transport> alike) override;

        QPointer<Transport> getNextNSTransport(const QString &preferredNS = QString());

        void backupTransport(QPointer<Transport>) override;
        bool hasMoreTransports() const override;
        bool hasTransport(QPointer<Transport>) const override;
        int  compare(QPointer<Transport> a, QPointer<Transport> b) const override;
        bool replace(QPointer<Transport> old, QPointer<Transport> newer) override;

    private:
        bool peerSupports(const QString &ns, const Features &peer, bool explicitChoice = false) const;

        Session                *_session = nullptr;
        QStringList             _transports;
        QList<TransportProfile> _profiles;
    };

}}
#endif
