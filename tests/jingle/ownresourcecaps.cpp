// SPDX-License-Identifier: LGPL-2.1-or-later
#include <QCoreApplication>
#include <QtCrypto>
#include <cstdlib>
#include <iris/jingle-session.h>
#include <iris/jingle.h>
#include <iris/xmpp.h>
#include <iris/xmpp_caps.h>
#include <iris/xmpp_client.h>
#include <iris/xmpp_features.h>
#include <iris/xmpp_tasks.h>
#include <iris/xmpp_xmlcommon.h>
#include <QDomDocument>

static void check(bool condition, const char *message)
{
    if (!condition) {
        qCritical("%s", message);
        std::exit(1);
    }
}

static void checkCapsVectors()
{
    using namespace XMPP;
    const auto parse = [](const QString &contents) {
        QDomDocument doc;
        check(XMLHelper::parseDocument(doc, QStringLiteral("<query xmlns='http://jabber.org/protocol/disco#info'>")
                                            + contents + QStringLiteral("</query>")), "Cannot parse caps vector");
        return DiscoItem::fromDiscoInfoResult(doc.documentElement());
    };
    const QString identity = QStringLiteral("<identity category='client' type='pc' name='Exodus 0.9.1'/>");
    const QString features = QStringLiteral("<feature var='http://jabber.org/protocol/caps'/>"
                                           "<feature var='http://jabber.org/protocol/disco#info'/>"
                                           "<feature var='http://jabber.org/protocol/disco#items'/>"
                                           "<feature var='http://jabber.org/protocol/muc'/>");
    const auto algo = QCryptographicHash::Sha1;
    check(parse(identity + features).capsHash(algo) == QStringLiteral("QgayPKawpkPSDYmwT/WM94uAlu0="),
          "Official XEP-0115 simple vector changed");
    check(parse(identity + identity + features).capsHash(algo).isEmpty(), "Duplicate identity accepted");
    check(parse(identity + features + features).capsHash(algo).isEmpty(), "Duplicate feature accepted");
    const auto complexIdentities = QStringLiteral("<identity xml:lang='en' category='client' name='Psi 0.11' type='pc'/>"
                                                  "<identity xml:lang='el' category='client' name='Ψ 0.11' type='pc'/>");
    const auto complexForm = QStringLiteral("<x xmlns='jabber:x:data' type='result'>"
                                           "<field var='FORM_TYPE' type='hidden'><value>urn:xmpp:dataforms:softwareinfo</value></field>"
                                           "<field var='ip_version' type='text-multi'><value>ipv4</value><value>ipv6</value></field>"
                                           "<field var='os'><value>Mac</value></field>"
                                           "<field var='os_version'><value>10.5.1</value></field>"
                                           "<field var='software'><value>Psi</value></field>"
                                           "<field var='software_version'><value>0.11</value></field></x>");
    check(parse(complexIdentities + features + complexForm).capsHash(algo) == QStringLiteral("q07IKJEyjvHSyhy//CH0CxmKi8w="),
          "Official XEP-0115 extended vector changed");
    const auto malformed = QStringLiteral("<x xmlns='jabber:x:data' type='result'>"
                                         "<field var='FORM_TYPE' type='hidden'><value>a</value><value>b</value></field></x>");
    check(parse(identity + features + malformed).capsHash(algo).isEmpty(), "Conflicting FORM_TYPE accepted");
    const auto ignored = QStringLiteral("<x xmlns='jabber:x:data' type='result'>"
                                       "<field var='FORM_TYPE' type='text-single'><value>a</value></field></x>");
    check(parse(identity + features + ignored).capsHash(algo) == parse(identity + features).capsHash(algo),
          "Nonhidden FORM_TYPE was not ignored");
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QCA::Initializer qca;
    checkCapsVectors();
    XMPP::Client     client;
    client.start(QStringLiteral("example.test"), QStringLiteral("owner"), QString(), QStringLiteral("desktop"));
    auto *caps = client.capsManager();
    caps->setEnabled(false); // Deterministic disco completion below; no network.
    XMPP::DiscoItem item;
    XMPP::Features  features;
    const QString   transport = QStringLiteral("urn:xmpp:jingle:transports:ibb:1");
    features.addFeature(transport);
    item.setFeatures(features);
    XMPP::CapsSpec  spec(QStringLiteral("https://iris.test/own-resource"), QCryptographicHash::Sha256,
                         item.capsHash(QCryptographicHash::Sha256));
    const XMPP::Jid peer(QStringLiteral("owner@example.test/phone"));
    caps->updateCaps(client.jid(), spec);
    check(!caps->capsEnabled(client.jid()), "Our exact resource must not query itself");
    caps->updateCaps(peer, spec);
    check(caps->capsEnabled(peer), "Another resource of our account lost its capabilities");
    XMPP::DiscoItem forged;
    caps->updateDisco(peer, forged);
    check(!caps->features(peer).test(transport), "Unverified disco poisoned the capabilities cache");
    caps->updateDisco(peer, item);
    check(caps->features(peer).test(transport), "Verified own-resource disco was not cached");
    XMPP::Jingle::Session session(client.jingleManager(), peer, XMPP::Jingle::Origin::Initiator);
    check(session.checkPeerCaps(transport), "Jingle cannot select a transport for another own resource");
    const XMPP::Jid occupant(QStringLiteral("room@conference.example.test/nick"));
    caps->observeCaps(occupant, spec);
    check(caps->features(occupant).test(transport), "Observation failed to reuse verified cached caps");
    // Unknown caps in a MUC presence must be recorded with discovery enabled,
    // even when the caps child appears before the muc#user marker. The client
    // has no connected stream in this fixture; eager disco is not permitted.
    XMPP::DiscoItem unknownItem;
    XMPP::Features unknownFeatures;
    unknownFeatures.addFeature(QStringLiteral("urn:iris:test:unseen-muc"));
    unknownItem.setFeatures(unknownFeatures);
    const XMPP::CapsSpec unknown(QStringLiteral("https://iris.test/unseen-muc"), QCryptographicHash::Sha256,
                                unknownItem.capsHash(QCryptographicHash::Sha256));
    const XMPP::Jid unseen(QStringLiteral("room@conference.example.test/unseen"));
    QDomDocument doc;
    auto presence = doc.createElement(QStringLiteral("presence"));
    presence.setAttribute(QStringLiteral("from"), unseen.full());
    presence.appendChild(unknown.toXml(&doc));
    presence.appendChild(doc.createElementNS(QStringLiteral("http://jabber.org/protocol/muc#user"),
                                            QStringLiteral("x")));
    doc.appendChild(presence);
    caps->setEnabled(true);
    XMPP::JT_PushPresence push(client.rootTask());
    check(push.take(presence), "MUC presence was not handled");
    check(caps->capsSpec(unseen) == unknown, "Unknown MUC caps were not recorded");
    check(!caps->features(unseen).test(QStringLiteral("urn:iris:test:unseen-muc")),
          "Unknown MUC caps unexpectedly resolved");
    int notified = 0;
    QObject::connect(caps, &XMPP::CapsManager::capsChanged, caps, [&](const XMPP::Jid &jid) {
        if (jid.compare(unseen))
            ++notified;
    });
    caps->updateDisco(unseen, unknownItem);
    check(notified == 1, "Verified discovery did not notify the observed occupant");
    check(caps->features(unseen).test(QStringLiteral("urn:iris:test:unseen-muc")), "Verified caps not reused");
    presence.setAttribute(QStringLiteral("type"), QStringLiteral("unavailable"));
    check(push.take(presence), "Unavailable MUC presence was not handled");
    check(!caps->capsEnabled(unseen), "Unavailable MUC presence retained caps");
    caps->setEnabled(false);
    caps->observeCaps(occupant, spec);
    caps->disableCaps(occupant);
    check(!caps->capsEnabled(occupant), "Departed occupant retained observed caps");
    caps->disableCaps(peer);
    check(!session.checkPeerCaps(transport), "Unavailable peer retained stale transport capabilities");
    return 0;
}
