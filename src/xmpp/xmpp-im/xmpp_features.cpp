/*
 * xmpp_features.cpp - XMPP entity features
 * Copyright (C) 2003  Justin Karneges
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

#include "xmpp_features.h"

#include "jingle-ft.h"
#include "jingle.h"

#include <QCoreApplication>
#include <QHash>
#include <QMap>
#include <QMutex>
#include <QString>
#include <QStringList>
#include <QVector>

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <utility>

using namespace XMPP;

namespace {
// IDs are meaningful only while a feature is retained. Freed slots are reused,
// so arbitrary namespaces received from the network do not accumulate forever.
using InternId = int;
using InternIds = QVector<InternId>;

class FeatureRegistry {
public:
    InternIds acquire(const QSet<QString> &names)
    {
        QMutexLocker locker(&mutex);
        InternIds ids;
        ids.reserve(names.size());
        for (const auto &name : names)
            ids.append(acquireLocked(name));
        std::sort(ids.begin(), ids.end());
        return ids;
    }

    InternId acquire(const QString &name)
    {
        QMutexLocker locker(&mutex);
        return acquireLocked(name);
    }

    void retain(const InternIds &ids)
    {
        QMutexLocker locker(&mutex);
        for (auto id : ids)
            ++entries[id].refs;
    }

    void release(const InternIds &ids)
    {
        QMutexLocker locker(&mutex);
        for (auto id : ids) {
            auto &entry = entries[id];
            Q_ASSERT(entry.refs);
            if (--entry.refs == 0) {
                index.remove(entry.name);
                entry.name.clear();
                available.append(id);
            }
        }
    }

    template<typename Names>
    bool containsAll(const InternIds &ids, const Names &names)
    {
        QMutexLocker locker(&mutex);
        for (const auto &name : names) {
            if (!containsLocked(ids, name))
                return false;
        }
        return true;
    }

    bool contains(const InternIds &ids, const QString &name)
    {
        QMutexLocker locker(&mutex);
        return containsLocked(ids, name);
    }

    QStringList names(const InternIds &ids)
    {
        QMutexLocker locker(&mutex);
        QStringList result;
        result.reserve(ids.size());
        for (auto id : ids)
            result.append(entries.at(id).name);
        return result;
    }

    QStringList names()
    {
        QMutexLocker locker(&mutex);
        return index.keys();
    }

private:
    struct Entry {
        QString     name;
        std::size_t refs = 0;
    };

    InternId acquireLocked(const QString &name)
    {
        const auto it = index.constFind(name);
        if (it != index.cend()) {
            ++entries[it.value()].refs;
            return it.value();
        }

        // Every live ID indexes one slot. Recycle unused slots before growing.
        InternId id;
        if (available.isEmpty()) {
            id = int(entries.size());
            entries.append(Entry {});
        } else {
            id = available.takeLast();
        }
        entries[id] = Entry { name, 1 };
        index.insert(entries[id].name, id);
        return id;
    }

    bool containsLocked(const InternIds &ids, const QString &name) const
    {
        const auto it = index.constFind(name);
        return it != index.cend() && std::binary_search(ids.cbegin(), ids.cend(), it.value());
    }

    QMutex                   mutex;
    QHash<QString, InternId> index;
    QVector<Entry>           entries;
    InternIds                available;
};

FeatureRegistry &featureRegistry()
{
    // Features may be used by global objects in other translation units.
    // Keep the registry itself alive until process exit to avoid teardown-order
    // dependencies; the namespace strings are still released with their users.
    static auto *const registry = new FeatureRegistry;
    return *registry;
}
} // namespace

class XMPP::FeatureSetData : public QSharedData {
public:
    FeatureSetData() = default;
    explicit FeatureSetData(const QSet<QString> &names) : ids(featureRegistry().acquire(names)) { }
    explicit FeatureSetData(InternIds values) : ids(std::move(values)) { featureRegistry().retain(ids); }
    FeatureSetData(const FeatureSetData &other) : QSharedData(other), ids(other.ids) { featureRegistry().retain(ids); }
    ~FeatureSetData() { featureRegistry().release(ids); }

    InternIds ids;
};

Features::Features() = default;

Features::Features(const QStringList &l) { setList(l); }

Features::Features(const QSet<QString> &s) { setList(s); }

Features::Features(const QString &str) { addFeature(str); }

Features::Features(const Features &) = default;
Features &Features::operator=(const Features &) = default;
Features::~Features() = default;

bool Features::isEmpty() const { return !d || d->ids.isEmpty(); }

QStringList Features::list() const
{
    return d ? featureRegistry().names(d->ids) : QStringList();
}

QStringList Features::registeredFeatures() { return featureRegistry().names(); }

void Features::setList(const QStringList &l)
{
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
    setList(QSet<QString>(l.begin(), l.end()));
#else
    setList(QSet<QString>::fromList(l));
#endif
}

void Features::setList(const QSet<QString> &l)
{
    d = l.isEmpty() ? nullptr : new FeatureSetData(l);
}

void Features::addFeature(const QString &s)
{
    if (test(s))
        return;
    if (!d)
        d = new FeatureSetData;
    auto &ids = d->ids; // Detach only on mutation.
    const auto id = featureRegistry().acquire(s);
    const auto pos = std::lower_bound(ids.cbegin(), ids.cend(), id) - ids.cbegin();
    ids.insert(pos, id);
}

bool Features::test(const QStringList &ns) const
{
    return ns.isEmpty() || (d && featureRegistry().containsAll(d->ids, ns));
}

bool Features::test(const QSet<QString> &ns) const
{
    return ns.isEmpty() || (d && featureRegistry().containsAll(d->ids, ns));
}

bool Features::test(const QString &ns) const
{
    return d && featureRegistry().contains(d->ids, ns);
}

bool Features::operator==(const Features &other) const
{
    return d.constData() == other.d.constData()
        || (d && other.d && d->ids == other.d->ids)
        || (isEmpty() && other.isEmpty());
}

Features &Features::operator+=(const Features &other)
{
    if (other.isEmpty() || d.constData() == other.d.constData())
        return *this;
    if (isEmpty()) {
        d = other.d;
        return *this;
    }
    // Avoid detaching either operand merely to read it.
    const auto &left = d.constData()->ids;
    const auto &right = other.d.constData()->ids;
    InternIds merged;
    merged.reserve(left.size() + right.size());
    std::set_union(left.cbegin(), left.cend(), right.cbegin(), right.cend(), std::back_inserter(merged));
    if (merged != left)
        d = new FeatureSetData(std::move(merged));
    return *this;
}

#define FID_MULTICAST "http://jabber.org/protocol/address"
bool Features::hasMulticast() const { return test(FID_MULTICAST); }

#define FID_AHCOMMAND "http://jabber.org/protocol/commands"
bool Features::hasCommand() const { return test(FID_AHCOMMAND); }

#define FID_REGISTER "jabber:iq:register"
bool Features::hasRegister() const { return test(FID_REGISTER); }

#define FID_SEARCH "jabber:iq:search"
bool Features::hasSearch() const { return test(FID_SEARCH); }

#define FID_GROUPCHAT "http://jabber.org/protocol/muc"
bool Features::hasGroupchat() const { return test(FID_GROUPCHAT); }

#define FID_VOICE "http://www.google.com/xmpp/protocol/voice/v1"
bool Features::hasVoice() const { return test(FID_VOICE); }

#define FID_GATEWAY "jabber:iq:gateway"
bool Features::hasGateway() const { return test(FID_GATEWAY); }

#define FID_QUERYVERSION "jabber:iq:version"
bool Features::hasVersion() const { return test(FID_QUERYVERSION); }

#define FID_DISCO "http://jabber.org/protocol/disco"
bool Features::hasDisco() const
{
    QSet<QString> ns;
    ns << FID_DISCO;
    ns << "http://jabber.org/protocol/disco#info";
    ns << "http://jabber.org/protocol/disco#items";

    return test(ns);
}

#define FID_CHATSTATE "http://jabber.org/protocol/chatstates"
bool Features::hasChatState() const { return test(FID_CHATSTATE); }

#define FID_VCARD "vcard-temp"
bool Features::hasVCard() const { return test(FID_VCARD); }

#define FID_VCARD4 "urn:ietf:params:xml:ns:vcard-4.0"
bool Features::hasVCard4() const { return test(FID_VCARD4); }

#define FID_MESSAGECARBONS "urn:xmpp:carbons:2"
bool Features::hasMessageCarbons() const { return test(FID_MESSAGECARBONS); }

bool Features::hasJingleFT() const { return test(Jingle::FileTransfer::NS); }

#define FID_JINGLEICEUDP "urn:xmpp:jingle:transports:ice-udp:1"
bool Features::hasJingleIceUdp() const { return test(FID_JINGLEICEUDP); }

#define FID_JINGLEICE "urn:xmpp:jingle:transports:ice:0"
bool Features::hasJingleIce() const { return test(FID_JINGLEICE); }

#define NS_CAPS "http://jabber.org/protocol/caps"
bool Features::hasCaps() const { return test(NS_CAPS); }

#define NS_CAPS_OPTIMIZE "http://jabber.org/protocol/caps#optimize"
bool Features::hasCapsOptimize() const { return test(NS_CAPS_OPTIMIZE); }

#define NS_DIRECT_MUC_INVITE "jabber:x:conference"
bool Features::hasDirectMucInvite() const { return test(NS_DIRECT_MUC_INVITE); }

#define FID_AVATAR_TO_VCARD_CONVERSION "urn:xmpp:pep-vcard-conversion:0"
bool Features::hasAvatarConversion() const
{
    return test(FID_AVATAR_TO_VCARD_CONVERSION);
}

// custom Psi actions
#define FID_ADD "psi:add"

class Features::FeatureName : public QObject {
    Q_OBJECT

public:
    FeatureName() : QObject(QCoreApplication::instance())
    {
        id2s[FID_Invalid]        = tr("ERROR: Incorrect usage of Features class");
        id2s[FID_None]           = tr("None");
        id2s[FID_Register]       = tr("Register");
        id2s[FID_Search]         = tr("Search");
        id2s[FID_Groupchat]      = tr("Groupchat");
        id2s[FID_Gateway]        = tr("Gateway");
        id2s[FID_Disco]          = tr("Service Discovery");
        id2s[FID_VCard]          = tr("vCard");
        id2s[FID_AHCommand]      = tr("Execute command");
        id2s[FID_QueryVersion]   = tr("Query version");
        id2s[FID_MessageCarbons] = tr("Message Carbons");

        // custom Psi actions
        id2s[FID_Add] = tr("Add to roster");

        // compute reverse map
        // QMap<QString, long>::Iterator it = id2s.begin();
        // for ( ; it != id2s.end(); ++it)
        //    s2id[it.data()] = it.key();

        id2f[FID_Register]       = FID_REGISTER;
        id2f[FID_Search]         = FID_SEARCH;
        id2f[FID_Groupchat]      = FID_GROUPCHAT;
        id2f[FID_Gateway]        = FID_GATEWAY;
        id2f[FID_Disco]          = FID_DISCO;
        id2f[FID_VCard]          = FID_VCARD;
        id2f[FID_AHCommand]      = FID_AHCOMMAND;
        id2f[FID_QueryVersion]   = FID_QUERYVERSION;
        id2f[FID_MessageCarbons] = FID_MESSAGECARBONS;

        // custom Psi actions
        id2f[FID_Add] = FID_ADD;
    }

    // QMap<QString, long> s2id;
    QMap<long, QString> id2s;
    QMap<long, QString> id2f;
};

static Features::FeatureName *featureName = nullptr;

long Features::id() const
{
    if (d && d->ids.size() > 1)
        return FID_Invalid;
    else if (hasRegister())
        return FID_Register;
    else if (hasSearch())
        return FID_Search;
    else if (hasGroupchat())
        return FID_Groupchat;
    else if (hasGateway())
        return FID_Gateway;
    else if (hasDisco())
        return FID_Disco;
    else if (hasVCard())
        return FID_VCard;
    else if (hasCommand())
        return FID_AHCommand;
    else if (test(FID_ADD))
        return FID_Add;
    else if (hasVersion())
        return FID_QueryVersion;

    return FID_None;
}

long Features::id(const QString &feature)
{
    Features f(feature);
    return f.id();
}

QString Features::feature(long id)
{
    if (!featureName)
        featureName = new FeatureName();

    return featureName->id2f[id];
}

Features &Features::operator<<(const QString &feature)
{
    addFeature(feature);
    return *this;
}

QString Features::name(long id)
{
    if (!featureName)
        featureName = new FeatureName();

    return featureName->id2s[id];
}

QString Features::name() const { return name(id()); }

QString Features::name(const QString &feature)
{
    Features f(feature);
    return f.name(f.id());
}

#include "xmpp_features.moc"
