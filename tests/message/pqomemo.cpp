// SPDX-License-Identifier: LGPL-2.1-or-later
#include "../../src/xmpp/xmpp-im/xmpp_pqomemo_payload_p.h"
#include "../omemo/fixture.h"
#include <iris/xmpp_pqomemo.h>

static QDomElement message(const Jid &from, const Jid &to)
{
    QDomDocument doc;
    auto         root = doc.createElementNS("jabber:client", "message");
    doc.appendChild(root);
    root.setAttribute("from", from.full());
    root.setAttribute("to", to.full());
    root.setAttribute("type", "chat");
    auto body = doc.createElementNS("jabber:client", "body");
    body.appendChild(doc.createTextNode("hidden message"));
    root.appendChild(body);
    auto replace = doc.createElementNS("urn:xmpp:message-correct:0", "replace");
    replace.setAttribute("id", "private-id");
    root.appendChild(replace);
    return root;
}
static QDomElement serialized(const QDomElement &e)
{
    QDomDocument doc;
    doc.appendChild(doc.importNode(e, true));
    auto wire = doc.toByteArray(-1);
    check(!wire.contains("hidden message") && !wire.contains("private-id"), "plaintext metadata leak");
    QDomDocument parsed;
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    check(bool(parsed.setContent(wire, QDomDocument::ParseOption::UseNamespaceProcessing)), "wire XML");
#else
    check(parsed.setContent(wire, true), "wire XML");
#endif
    return parsed.documentElement();
}
static void vectors()
{
    using namespace XMPP::PqPayload;
    const auto       aad = binding("alice@example.com", "bob@example.com", 42);
    const QByteArray mk(32, 7);
    check(commitment(mk, aad).toHex()
              == "e04e685382db88563a43d2a5d55218bf917b5b57989b377636d88cf7f479bfc5"
                 "31b5a1a87a4eeef2909d8510a27f0b83e9f183361686ad5a3b00194794bde224",
          "5.5.2 commitment");
    check(derive(mk, aad, "monocles:omemo2:payload:v3", 44).toHex()
              == "91d133b399016d8ed75e9e585ecdcd7ffb1c95b9b364e188784ccbab610d97e7058b5c01dd3d1eac0e564269",
          "5.5.2 key and IV");
    QDomDocument doc;
    auto         ns     = PqOmemoEncryption::namespaceUri();
    auto         bundle = doc.createElementNS(ns, "bundle");
    doc.appendChild(bundle);
    auto append = [&](QString tag, QByteArray value) {
        auto k = doc.createElementNS(ns, tag);
        k.appendChild(doc.createTextNode(QString::fromLatin1(value.toBase64())));
        bundle.appendChild(k);
    };
    append("ik", QByteArray(32, 0x11));
    append("pq-ik", QByteArray(2592, 0x22));
    check(PqOmemoEncryption::fingerprint(bundle).toHex()
              == "6b6ea370b7cbc0078f992487b235ab384a7f272b232e508a2d27da9b42f1def7"
                 "f2def0daffbdfd91a33065c1e383473a1eacce6e5709833d286c5e399e19c77a",
          "4.9.3 hybrid fingerprint");
}
static void publicationTraffic(Endpoint &peer)
{
    using Mode  = PqOmemoEncryption::PublicationMode;
    using Stage = PqOmemoEncryption::PublicationStage;
    Endpoint   local("publication");
    QByteArray snapshot;
    auto       save = [&](const QByteArray &bytes) {
        snapshot = bytes;
        return true;
    };
    PqOmemoEncryption initial(local.jid, local.trust, save);
    check(initial.setup({ }), "publication setup");
    const auto                     owner = local.jid.bare(), itemId = QString::number(initial.deviceId());
    const auto                     bundles = initial.bundlesNode(), devices = initial.devicesNode();
    int                            writes = 0, reads = 0, lists = 0, updates = 0, probes = 0;
    QList<Stage>                   stages;
    PqOmemoEncryption::Publication options;
    options.label    = "Phone";
    options.progress = [&](Stage stage) { stages.append(stage); };
    bool disco       = true;
    replyOverride    = [&](const QDomElement &iq, const Jid &) {
        const auto pubsub = iq.firstChildElement("pubsub");
        const auto set    = pubsub.firstChildElement("publish").attribute("node");
        const auto get    = pubsub.firstChildElement("items").attribute("node");
        writes += set == bundles;
        reads += get == bundles;
        updates += set == devices;
        lists += get == devices;
        const auto query = iq.firstChildElement("query");
        if (query.namespaceURI() != "http://jabber.org/protocol/disco#items" || query.attribute("node") != bundles)
            return QDomElement();
        ++probes;
        if (!disco)
            return error(iq, "feature-not-implemented");
        auto result = reply(iq, "result");
        auto answer = query.cloneNode(false).toElement();
        result.appendChild(answer);
        for (const auto &id : pep.value(owner).value(bundles).keys()) {
            auto entry = answer.ownerDocument().createElementNS(query.namespaceURI(), "item");
            entry.setAttribute("jid", owner);
            entry.setAttribute("name", id);
            answer.appendChild(entry);
        }
        return result;
    };
    auto run = [&](PqOmemoEncryption &method, Mode mode = Mode::Check) {
        writes = reads = lists = updates = probes = 0;
        stages.clear();
        options.mode = mode;
        auto *job    = wait(method.synchronize(&local.client, options), local, peer);
        if (job->success()) {
            options.receipt = job->metadata().details.value("bundleReceipt").toByteArray();
            check(!options.receipt.isEmpty(), "successful publication has no receipt");
            check(wait(method.refreshOwnDevices(&local.client, job->stanza()), local, peer)->success(),
                  "reuse published device list");
        }
        return job->success();
    };
    check(run(initial) && writes == 1 && lists == 1 && updates == 1
              && stages == QList<Stage> { Stage::PublishBundle, Stage::ReadDevices, Stage::PublishDevices },
          "first publication or duplicate list fetch");
    const auto        first = pep[owner][devices]["current"].cloneNode(true).toElement();
    PqOmemoEncryption restored(local.jid, local.trust, save);
    check(restored.setup(snapshot) && run(restored) && probes == 1 && !reads && !writes && !updates && lists == 1
              && stages == QList<Stage> { Stage::CheckBundle, Stage::ReadDevices },
          "unchanged reconnect transferred the PQ bundle");
    check(PqOmemoEncryption::sameDeviceList(first, pep[owner][devices]["current"]), "self echo not recognized");
    options.label = "Laptop";
    check(run(restored, Mode::Rename) && !writes && !reads && !probes && lists == 1 && updates == 1
              && !PqOmemoEncryption::sameDeviceList(first, pep[owner][devices]["current"])
              && PqOmemoEncryption::sameDeviceList(first, pep[owner][devices]["current"], restored.deviceId()),
          "rename traffic");
    auto changed = first.cloneNode(true).toElement();
    auto other = changed.ownerDocument().createElementNS(restored.namespaceUri(), "device");
    other.setAttribute("id", restored.deviceId() == 42 ? 43 : 42);
    changed.appendChild(other);
    check(!PqOmemoEncryption::sameDeviceList(first, changed, restored.deviceId()), "missed a new sibling");
    disco = false;
    check(run(restored) && probes == 1 && reads == 1 && !writes, "fallback unnecessarily republished");
    auto keys = pep[owner][bundles][itemId].firstChildElement("kem-prekeys");
    keys.removeChild(keys.firstChildElement());
    check(run(restored) && reads == 1 && writes == 1, "stale server keys were ignored");
    disco = true;
    pep[owner][bundles].remove(itemId);
    rejectPepWrite = [&](const QString &node) { return node == bundles; };
    check(!run(restored) && writes == 1 && !updates, "missing item or rejected repair ignored");
    rejectPepWrite = { };
    check(run(restored) && writes == 1 && pep[owner][bundles].contains(itemId), "failed repair not retried");
    check(run(restored, Mode::Force) && writes == 1 && !reads && !probes, "manual publication suppressed");
    pep[owner][devices].clear();
    check(run(restored) && !writes && updates == 1, "device list recovery rewrote bundle");
    pep[owner].remove(devices);
    check(run(restored) && !writes && updates == 1, "deleted device node not restored");
    pep[owner][devices]["current"] = pepDocument.createElement("invalid");
    check(!run(restored) && !writes && !updates, "overwrote malformed device list");
    replyOverride = { };
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QCA::Initializer qca;
    vectors();
    Endpoint   alice("alice"), bob("bob");
    publicationTraffic(alice);
    QByteArray sa, sb;
    bool       fail = false;
    auto       save = [&](const QByteArray &v) {
        if (fail)
            return false;
        sb = v;
        return true;
    };
    PqOmemoEncryption a(alice.jid, alice.trust, [&](const QByteArray &v) {
        sa = v;
        return true;
    });
    PqOmemoEncryption b(bob.jid, bob.trust, save);
    check(a.setup({}) && b.setup({}), "create devices");
    check(a.name() == QStringLiteral("PQ-OMEMO"), "PQ display name");
    auto am = alice.client.encryptionManager(), bm = bob.client.encryptionManager();
    check(am->registerMethod(&a) && bm->registerMethod(&b), "registration");
    check(wait(a.publish(&alice.client), alice, bob)->success(), "Alice PEP publication");
    check(!b.publish(&bob.client, QString(53, 'a'))->success() && !b.publish(&bob.client, "a\nb")->success(),
          "invalid device label accepted");
    const auto name = QString::fromUtf8("Телефон Боба");
    check(wait(b.publish(&bob.client, name), alice, bob)->success(), "Bob PEP publication");
    const auto labels = [&] {
        auto *job = wait(a.refresh(&alice.client, bob.jid), alice, bob);
        check(job->error() == EncryptionJob::Error::UntrustedIdentity, "labels must not grant trust");
        return job->metadata().details.value("labels").toMap();
    };
    const auto record = [&] { return pep[bob.jid.bare()][b.devicesNode()]["current"].firstChildElement("device"); };
    const auto id     = QString::number(b.deviceId());
    check(labels().value(id).toString() == name, "signed PQ label before trust");
    record().setAttribute("label", "replacement");
    check(labels().isEmpty(), "modified label accepted");
    record().removeAttribute("labelsig");
    check(labels().isEmpty(), "unsigned label accepted");
    check(wait(b.publish(&bob.client, "Desktop"), alice, bob)->success() && labels().value(id).toString() == "Desktop",
          "rename existing device");
    check(wait(b.publish(&bob.client), alice, bob)->success() && labels().value(id).toString() == "Desktop",
          "republication lost name");
    check(wait(b.publish(&bob.client, QStringLiteral("")), alice, bob)->success() && labels().isEmpty()
              && !record().hasAttribute("label") && !record().hasAttribute("labelsig"),
          "remove PQ label");
    auto *published = wait(b.publish(&bob.client, name), alice, bob);
    check(published->success(), "restore signed name");
    PqOmemoEncryption::Publication previous;
    previous.receipt = published->metadata().details.value("bundleReceipt").toByteArray();
    check(!pep.value(alice.jid.bare()).contains(OmemoEncryption::devicesNode()), "classical node touched");
    check(!a.setBundles(bob.jid, { { b.deviceId(), b.bundle() } }), "untrusted key");
    auto trust = [](Endpoint &e, const Jid &peer, const PqOmemoEncryption &m) {
        check(e.trust.setTrustLevel(m.id(), peer, m.fingerprint(), EncryptionTrustLevel::Authenticated), "trust");
    };
    trust(alice, bob.jid, b);
    trust(bob, alice.jid, a);
    auto bad = b.bundle();
    auto kem = bad.firstChildElement("kem-prekeys");
    kem.removeChild(kem.firstChildElement());
    check(!a.setBundles(bob.jid, { { b.deviceId(), bad } }), "tampered KEM list");
    check(wait(a.refresh(&alice.client, bob.jid), alice, bob)->success(), "Alice PEP discovery");
    const auto original = sb;
    fail                = true;
    check(wait(b.refresh(&bob.client, alice.jid), alice, bob)->error() == EncryptionJob::Error::StorageError
              && sb == original,
          "PEP storage failure");
    fail = false;
    check(wait(b.refresh(&bob.client, alice.jid), alice, bob)->success(), "Bob PEP discovery retry");
    auto caps = EncryptionMethod::XmppStanza | EncryptionMethod::FullContent;
    auto tx = am->startSession(a.id(), caps, {}), rx = bm->startSession(b.id(), caps, {});
    check(tx && rx, "session");
    const auto sender = alice.jid.withResource("desktop"), recipient = bob.jid.withResource("phone");
    auto       sent = tx->encrypt(message(sender, recipient));
    check(sent->success(), "encrypt");
    auto xml = serialized(sent->stanza());
    check(bm->methodForStanza(xml) == &b, "dispatch");
    auto before = sb;
    for (const QString name : { "commit", "payload", "pq-sig", "ik-sig" }) {
        auto altered = xml.cloneNode(true).toElement();
        auto text    = altered.elementsByTagNameNS(b.id(), name).at(0).firstChild();
        auto value   = text.nodeValue();
        check(!value.isEmpty(), "missing field");
        value[0] = value[0] == 'A' ? 'B' : 'A';
        text.setNodeValue(value);
        check(!rx->decrypt(altered)->success() && sb == before, "tamper advanced state");
    }
    auto other = xml.cloneNode(true).toElement();
    other.elementsByTagNameNS(b.id(), "keys").at(0).toElement().setAttribute("jid", "mallory@example.test");
    check(!rx->decrypt(other)->success() && sb == before, "wrong key owner");
    fail = true;
    check(rx->decrypt(xml)->error() == EncryptionJob::Error::StorageError && sb == before, "storage rollback");
    fail          = false;
    auto received = rx->decrypt(xml);
    check(received->success(), "decrypt");
    check(received->stanza().attribute("from") == sender.full()
              && received->stanza().attribute("to") == recipient.full(),
          "resource routing");
    check(received->metadata().fullContentAuthenticated
              && received->stanza().firstChildElement("body").text() == "hidden message"
              && received->stanza().firstChildElement("replace").attribute("id") == "private-id",
          "SCE restore");
    check(received->metadata().details.value("bundleChanged").toBool(), "replenish prekeys");
    int replacements = 0;
    onStanza = [&](const Endpoint &, QDomElement &iq) {
        if (iq.firstChildElement("pubsub").firstChildElement("publish").attribute("node") == b.bundlesNode())
            ++replacements;
    };
    check(wait(b.synchronize(&bob.client, previous), alice, bob)->success() && replacements == 1,
          "consumed prekey did not trigger publication");
    onStanza = {};
    check(!rx->decrypt(xml)->success(), "replay");
    bm->unregisterMethod(&b);
    PqOmemoEncryption restored(bob.jid, bob.trust, save);
    check(restored.setup(sb) && bm->registerMethod(&restored), "restart");
    rx = bm->startSession(b.id(), caps, {});
    check(!rx->decrypt(xml)->success(), "replay after restart");
    auto reply = rx->encrypt(message(bob.jid, alice.jid));
    check(reply->success(), "reply");
    auto wire = serialized(reply->stanza());
    check(wire.elementsByTagNameNS(b.id(), "pq-auth").isEmpty(), "unexpected prekey");
    check(tx->decrypt(wire)->success(), "ratchet reply");
    QByteArray        sc;
    PqOmemoEncryption second(bob.jid, bob.trust, [&](const QByteArray &v) {
        sc = v;
        return true;
    });
    check(second.setup({}) && wait(second.publish(&bob.client), alice, bob)->success(), "publish second device");
    check(labels().size() == 1 && labels().value(id).toString() == name, "unnamed sibling changed signed label");
    auto sibling = record().nextSiblingElement("device");
    check(sibling.attribute("id") == QString::number(second.deviceId()), "missing sibling");
    sibling.setAttribute("label", name);
    sibling.setAttribute("labelsig", record().attribute("labelsig"));
    check(!labels().contains(QString::number(second.deviceId())), "label signed by another device accepted");
    check(!tx->encrypt(message(alice.jid, bob.jid))->success(), "partial delivery");
    trust(alice, bob.jid, second);
    check(wait(a.refresh(&alice.client, bob.jid), alice, bob)->success(), "approve second device");
    check(second.setBundles(alice.jid, { { a.deviceId(), a.bundle() } }), "second device sender pin");
    EncryptionManager manager;
    check(manager.registerMethod(&second), "second device registration");
    auto rx2   = manager.startSession(second.id(), caps, {});
    auto multi = tx->encrypt(message(alice.jid, bob.jid));
    check(multi->success(), "multi-device encrypt");
    auto both = serialized(multi->stanza());
    check(both.elementsByTagNameNS(b.id(), "key").size() == 2, "missing recipient");
    check(rx->decrypt(both)->success() && rx2->decrypt(both)->success(), "mixed prekey and ratchet recipients");
    alice.trust.setTrustLevel(b.id(), bob.jid, b.fingerprint(), EncryptionTrustLevel::Distrusted);
    check(!tx->encrypt(message(alice.jid, bob.jid))->success(), "revoked pin");
    return 0;
}
