/*
 * jignle-nstransportslist.cpp - Simple transport selector based on sorted namespaces list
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

#include "jingle-nstransportslist.h"
#include "jingle-session.h"

namespace XMPP { namespace Jingle {

    NSTransportsList::NSTransportsList(Session *session, const QStringList &transports) :
        _session(session), _transports(transports)
    {
        for (const auto &ns : transports)
            _profiles.append(TransportProfile { ns, {}, {} });
    }

    NSTransportsList::NSTransportsList(Session *session, const QList<TransportProfile> &profiles) :
        _session(session), _profiles(profiles)
    {
        for (const auto &profile : profiles) {
            _transports.removeAll(profile.ns);
            _transports.append(profile.ns);
        }
    }

    bool NSTransportsList::peerSupports(const QString &ns, const Features &peer, bool explicitChoice) const
    {
        // A caller may explicitly offer a standalone transport (e.g. IBB)
        // before disco completes. Layered profiles still need all dependencies.
        const bool advertised = peer.test(ns);
        for (const auto &profile : _profiles) {
            if (profile.ns != ns)
                continue;
            if (explicitChoice && profile.requiredCaps.isEmpty())
                return true;
            if (advertised && peer.test(profile.requiredCaps))
                return true;
        }
        return false;
    }

    QPointer<Transport> NSTransportsList::getNextTransport() { return getNextNSTransport(); }

    QPointer<Transport> NSTransportsList::getAlikeTransport(QPointer<Transport> alike)
    {
        return getNextNSTransport(alike->pad()->ns());
    }

    QPointer<Transport> NSTransportsList::getNextNSTransport(const QString &preferredNS)
    {
        if (_transports.isEmpty()) {
            return QPointer<Transport>();
        }

        int idx = _transports.indexOf(preferredNS);
        if (idx == -1)
            idx = _transports.size() - 1;

        const auto peer = _session->peerFeatures();
        do {
            const auto ns = _transports.at(idx);
            if (peerSupports(ns, peer)) {
                if (auto transport = _session->newOutgoingTransport(ns))
                    return transport;
            }
            _transports.removeAt(idx);
            idx = _transports.size() - 1;
        } while (idx != -1);

        return QPointer<Transport>();
    }

    void NSTransportsList::backupTransport(QPointer<Transport> tr) { _transports += tr->pad()->ns(); }

    bool NSTransportsList::hasMoreTransports() const { return !_transports.isEmpty(); }

    bool NSTransportsList::hasTransport(QPointer<Transport> t) const
    {
        return t && _transports.indexOf(t->pad()->ns()) != -1;
    }

    int NSTransportsList::compare(QPointer<Transport> a, QPointer<Transport> b) const
    {
        int idxA = -1;
        if (a)
            idxA = _transports.indexOf(a->pad()->ns());
        int idxB = -1;
        if (b)
            idxB = _transports.indexOf(b->pad()->ns());
        return idxA < idxB ? -1 : idxA > idxB ? 1 : 0;
    }

    bool NSTransportsList::replace(QPointer<Transport> old, QPointer<Transport> newer)
    {
        if (!newer || !canReplace(old, newer))
            return false;
        // A remote offer is negotiated from its actual transport element.
        // Recheck local choices too, including reuse of a previous transport.
        if (newer->isLocal() && newer->pad()->manager()
            && !peerSupports(newer->pad()->ns(), _session->peerFeatures(), true))
            return false;
        _transports.removeAll(newer->pad()->ns());
        return true;
    }

}}
