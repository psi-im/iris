// SPDX-License-Identifier: LGPL-2.1-or-later
// Regression coverage for malformed and future XMPP error conditions.
// Uses the real XML stream parser and CoreProtocol state machine without a network.
#include "../../src/xmpp/xmpp-core/protocol.h"

#include <QByteArray>
#include <QCoreApplication>
#include <cstdlib>
#include <variant>

#ifdef TEST_STATIC_QCA
#include <QtPlugin>
#ifdef Q_OS_WIN
Q_IMPORT_PLUGIN(qca_wincrypto)
#else
Q_IMPORT_PLUGIN(qca_ossl)
#endif
#endif

using namespace XMPP;

static void check(bool condition, const char *message)
{
    if (!condition) {
        qCritical("%s", message);
        std::exit(1);
    }
}

static QByteArray streamOpen()
{
    return QByteArrayLiteral("<stream:stream xmlns:stream='http://etherx.jabber.org/streams' "
                             "xmlns='jabber:client' from='example.test' version='1.0'>");
}

static void beginClient(CoreProtocol &protocol, const QByteArray &features, bool tls = true)
{
    protocol.startClientOut(Jid(QStringLiteral("alice@example.test/desktop")), false, tls, true, false);
    check(protocol.processStep() && protocol.event == XmlProtocol::ESend, "Failed to send stream header");
    protocol.addIncomingData(streamOpen() + features);
    check(protocol.processStep() && protocol.event == XmlProtocol::ERecvOpen, "Failed to parse stream header");
    check(protocol.processStep() && protocol.event == BasicProtocol::EFeatures, "Failed to parse stream features");
}

static BasicProtocol::SASLCond saslFailure(const QByteArray        &failure,
                                           QHash<QString, QString> *localizedDescriptions = nullptr)
{
    CoreProtocol protocol;
    beginClient(protocol,
                QByteArrayLiteral("<stream:features><mechanisms xmlns='urn:ietf:params:xml:ns:xmpp-sasl'>"
                                  "<mechanism>PLAIN</mechanism></mechanisms></stream:features>"));

    check(!protocol.processStep() && protocol.need == BasicProtocol::NSASLFirst, "SASL mechanism was not requested");
    protocol.setSASLFirst(QStringLiteral("PLAIN"), {});
    check(protocol.processStep() && protocol.event == XmlProtocol::ESend, "SASL auth was not sent");
    protocol.addIncomingData(failure);
    check(protocol.processStep() && protocol.event == XmlProtocol::EError, "Missing SASL failure event");
    check(protocol.errorCode == BasicProtocol::ErrAuth, "Wrong SASL error code");
    check(protocol.errCond.has_value(), "SASL failure left errCond disengaged");
    if (localizedDescriptions)
        *localizedDescriptions = protocol.errLangText;
    const auto *cond = std::get_if<BasicProtocol::SASLCond>(&*protocol.errCond);
    check(cond != nullptr, "Wrong SASL error condition type");
    return *cond;
}

static std::optional<BasicProtocol::ErrorCond> bindingFailure(const QByteArray &error)
{
    CoreProtocol protocol;
    // Simulate an authenticated stream; no QCA plugin or network is needed.
    protocol.setSASLAuthed();
    beginClient(protocol,
                QByteArrayLiteral("<stream:features><bind xmlns='urn:ietf:params:xml:ns:xmpp-bind'/>"
                                  "</stream:features>"));
    check(protocol.processStep() && protocol.event == XmlProtocol::ESend, "Binding request was not sent");
    protocol.addIncomingData(error);
    check(protocol.processStep() && protocol.event == XmlProtocol::EError, "Missing binding error event");
    check(protocol.errorCode == BasicProtocol::ErrBind, "Wrong binding error code");
    return protocol.errCond;
}

static void testSasl()
{
    using Cond          = BasicProtocol::SASLCond;
    const QByteArray ns = QByteArrayLiteral("urn:ietf:params:xml:ns:xmpp-sasl");
    check(saslFailure("<failure xmlns='" + ns + "'><not-authorized/></failure>") == Cond::NotAuthorized,
          "Known SASL condition changed");
    check(saslFailure("<s:failure xmlns:s='" + ns + "'><s:temporary-auth-failure/></s:failure>")
              == Cond::TemporaryAuthFailure,
          "Prefixed SASL condition not recognized");
    check(saslFailure("<failure xmlns='" + ns
                      + "'><text>Try later</text>"
                        "<account-disabled/></failure>")
              == Cond::AccountDisabled,
          "Text preceding SASL condition masked condition");

    // Exact SASL failure payload from a real Psi crash. The server
    // violates RFC 6120's condition-before-text ordering; that must not
    // cause the protocol or ClientStream to dereference an empty optional.
    QHash<QString, QString> descriptions;
    check(saslFailure(QByteArrayLiteral("<failure xmlns='urn:ietf:params:xml:ns:xmpp-sasl'>"
                                        "<text xml:lang='en'>Invalid username or password</text>"
                                        "<not-authorized/></failure>"),
                      &descriptions)
              == Cond::NotAuthorized,
          "Real-world text-first SASL failure was not recognized");
    check(descriptions.value(QStringLiteral("en")) == QStringLiteral("Invalid username or password"),
          "SASL failure lost xml:lang on its description");
    check(saslFailure("<failure xmlns='" + ns + "'><new-condition/></failure>") == Cond::NotAuthorized,
          "Unknown SASL condition must be treated as not-authorized (RFC 6120)");
    check(saslFailure("<failure xmlns='" + ns + "'><text>Only text</text></failure>") == Cond::NotAuthorized,
          "Text-only SASL failure was not handled");
    check(saslFailure("<failure xmlns='" + ns + "'/>") == Cond::NotAuthorized, "Empty SASL failure was not handled");
}

static void testBinding()
{
    const QByteArray errorOpen  = QByteArrayLiteral("<iq id='bind_1' type='error'><error type='cancel'>");
    const QByteArray errorClose = QByteArrayLiteral("</error></iq>");
    const QByteArray ns         = QByteArrayLiteral("urn:ietf:params:xml:ns:xmpp-stanzas");

    const auto conflict = bindingFailure(errorOpen + "<text xmlns='" + ns
                                         + "'>Resource busy</text>"
                                           "<conflict xmlns='"
                                         + ns + "'/>" + errorClose);
    check(conflict.has_value() && std::holds_alternative<BasicProtocol::BindCond>(*conflict)
              && std::get<BasicProtocol::BindCond>(*conflict) == BasicProtocol::BindCond::BindConflict,
          "Text preceding binding condition masked conflict");

    const auto unknown = bindingFailure(errorOpen + "<service-unavailable xmlns='" + ns + "'/>" + errorClose);
    check(!unknown.has_value(), "Unknown binding condition unexpectedly classified");

    const auto missing = bindingFailure(errorOpen + "<text xmlns='" + ns + "'>No condition</text>" + errorClose);
    check(!missing.has_value(), "Text-only binding error unexpectedly classified");
}

static void testStream()
{
    CoreProtocol protocol;
    protocol.startClientOut(Jid(QStringLiteral("alice@example.test/desktop")), false, true, true, false);
    check(protocol.processStep() && protocol.event == XmlProtocol::ESend, "Failed to send stream header");
    protocol.addIncomingData(streamOpen()
                             + "<stream:error><s:future-condition "
                               "xmlns:s='urn:ietf:params:xml:ns:xmpp-streams'/>"
                               "<text xmlns='urn:ietf:params:xml:ns:xmpp-streams' "
                               "xml:lang='en'>Unknown failure</text></stream:error>");
    check(protocol.processStep() && protocol.event == XmlProtocol::ERecvOpen, "Failed to parse stream header");
    check(protocol.processStep() && protocol.event == XmlProtocol::EError, "Missing stream error event");
    check(protocol.errorCode == BasicProtocol::ErrStream, "Wrong stream error code");
    check(protocol.errCond.has_value() && std::holds_alternative<BasicProtocol::StreamCond>(*protocol.errCond)
              && std::get<BasicProtocol::StreamCond>(*protocol.errCond)
                  == BasicProtocol::StreamCond::UndefinedCondition,
          "Unknown stream condition was not normalized");
    check(protocol.errLangText.value(QStringLiteral("en")) == QStringLiteral("Unknown failure"),
          "Stream error lost xml:lang on its description");
}

static void testSasl2()
{
    const auto features = QByteArrayLiteral(
        "<stream:features><mechanisms xmlns='urn:ietf:params:xml:ns:xmpp-sasl'><mechanism>EXTERNAL</mechanism>"
        "</mechanisms><authentication xmlns='urn:xmpp:sasl:2'><mechanism>SCRAM-SHA-1</mechanism>"
        "<mechanism>PLAIN</mechanism><inline><sm xmlns='urn:xmpp:sm:3'/></inline></authentication></stream:features>");
    {
        CoreProtocol protocol;
        beginClient(protocol, features, false);
        check(protocol.features.sasl2_mechs.isEmpty() && !protocol.features.sasl_mechs.contains("PLAIN"),
              "Exposed SASL2 mechanisms without TLS");
    }
    {
        CoreProtocol protocol;
        protocol.sm.state().setEnabled(true);
        protocol.sm.state().resumption_id = QStringLiteral("old");
        beginClient(protocol, QByteArrayLiteral("<stream:features><authentication xmlns='urn:xmpp:sasl:2'>"
                                              "<mechanism>PLAIN</mechanism></authentication></stream:features>"));
        check(!protocol.processStep() && protocol.need == BasicProtocol::NSASLFirst, "SASL2-only offer ignored");
        protocol.setSASLFirst(QStringLiteral("PLAIN"), "initial");
        check(protocol.processStep() && !protocol.takeOutgoingData().contains("<resume"), "Unadvertised inline resume");
        protocol.addIncomingData("<success xmlns='urn:xmpp:sasl:2'><authorization-identifier>alice@example.test"
                                 "</authorization-identifier></success><stream:features>"
                                 "<bind xmlns='urn:ietf:params:xml:ns:xmpp-bind'/><sm xmlns='urn:xmpp:sm:3'/>"
                                 "</stream:features>");
        check(protocol.processStep() && protocol.event == BasicProtocol::ESASLSuccess, "SASL2 login failed");
        check(!protocol.processStep() && protocol.need == BasicProtocol::NSASLLayer, "SASL layer not selected");
        check(protocol.processStep() && protocol.event == BasicProtocol::EFeatures, "Missing features");
        check(protocol.processStep() && protocol.takeOutgoingData().contains("<resume "), "Standalone resume lost");
    }
    auto start = [&](CoreProtocol &protocol, const QString &mechanism) {
        beginClient(protocol, features);
        check(!protocol.processStep() && protocol.need == BasicProtocol::NSASLFirst, "Missing SASL request");
        protocol.takeOutgoingData();
        protocol.setSASLFirst(mechanism, "initial");
        check(protocol.processStep() && protocol.event == XmlProtocol::ESend, "Missing authentication");
        return protocol.takeOutgoingData();
    };
    const auto identity = QByteArrayLiteral("<authorization-identifier>alice@example.test</authorization-identifier>");
    {
        CoreProtocol protocol;
        const auto auth = start(protocol, QStringLiteral("PLAIN"));
        check(auth.contains("<authenticate ") && auth.contains("urn:xmpp:sasl:2")
                  && auth.contains("<initial-response") && auth.contains("aW5pdGlhbA==") && !auth.contains("<resume"),
              "Wrong SASL2 initiation");
        protocol.addIncomingData("<success xmlns='urn:xmpp:sasl:2'>" + identity
                                 + "</success><stream:features><bind xmlns='urn:ietf:params:xml:ns:xmpp-bind'/>"
                                   "</stream:features>");
        check(protocol.processStep() && protocol.event == BasicProtocol::ESASLSuccess, "Missing SASL2 success");
        check(!protocol.processStep() && protocol.need == BasicProtocol::NSASLLayer, "Missing layer transition");
        check(protocol.processStep() && protocol.event == BasicProtocol::EFeatures, "Lost coalesced features");
        check(protocol.processStep() && protocol.event == XmlProtocol::ESend, "Expected ordinary resource binding");
        const auto wire = protocol.takeOutgoingData();
        check(wire.contains("<bind ") && !wire.contains("stream:stream"), "SASL2 restarted the stream");
    }
    {
        CoreProtocol protocol;
        const auto auth = start(protocol, QStringLiteral("EXTERNAL"));
        check(auth.contains("<auth ") && !auth.contains("sasl:2"), "Legacy-only mechanism switched profiles");
    }
    {
        CoreProtocol protocol;
        start(protocol, QStringLiteral("PLAIN"));
        protocol.addIncomingData("<failure xmlns='urn:xmpp:sasl:2'>"
                                 "<not-authorized xmlns='urn:ietf:params:xml:ns:xmpp-sasl'/>"
                                 "<text>Denied</text></failure>");
        check(protocol.processStep() && protocol.event == XmlProtocol::EError
                  && protocol.errorCode == BasicProtocol::ErrAuth && protocol.errLangText.value("") == "Denied",
              "Lost SASL2 failure");
    }
    {
        CoreProtocol protocol;
        start(protocol, QStringLiteral("PLAIN"));
        protocol.addIncomingData("<continue xmlns='urn:xmpp:sasl:2'><tasks><task>otp</task></tasks></continue>");
        check(protocol.processStep() && protocol.event == XmlProtocol::EError
                  && protocol.errorCode == BasicProtocol::ErrAuth && !protocol.isReady(),
              "Unsupported authentication task must not start a session");
    }
    enum Result { Resumed, Failed, WrongId, Missing };
    for (const auto mode : { Resumed, Failed, WrongId, Missing }) {
        CoreProtocol protocol;
        protocol.sm.state().setEnabled(true);
        protocol.sm.state().resumption_id = QStringLiteral("previous");
        protocol.sm.state().received_count = 9;
        QDomDocument doc;
        protocol.sm.addUnacknowledgedStanza(doc.createElement(QStringLiteral("message")));
        protocol.sm.addUnacknowledgedStanza(doc.createElement(QStringLiteral("presence")));
        const auto auth = start(protocol, QStringLiteral("SCRAM-SHA-1"));
        check(auth.contains("<resume ") && auth.contains("previous") && auth.contains("9"), "Missing inline request");
        protocol.addIncomingData("<challenge xmlns='urn:xmpp:sasl:2'>dGVzdA==</challenge>");
        check(!protocol.processStep() && protocol.need == BasicProtocol::NSASLNext && protocol.saslStep() == "test",
              "SASL2 challenge lost");
        protocol.setSASLNext("answer");
        check(protocol.processStep() && protocol.takeOutgoingData().contains("urn:xmpp:sasl:2"), "Wrong response");
        QByteArray result;
        if (mode == Resumed)
            result = "<resumed xmlns='urn:xmpp:sm:3' previd='previous' h='1'/>";
        if (mode == Failed)
            result = "<failed xmlns='urn:xmpp:sm:3' h='1'/>";
        if (mode == WrongId)
            result = "<resumed xmlns='urn:xmpp:sm:3' previd='wrong' h='1'/>";
        protocol.addIncomingData("<success xmlns='urn:xmpp:sasl:2'><additional-data>ZmluYWw=</additional-data>"
                                 + identity + result + "</success>");
        if (mode == WrongId || mode == Missing) {
            check(protocol.processStep() && protocol.event == XmlProtocol::EError
                      && protocol.sm.state().send_queue.size() == 2, "Accepted mismatched or absent resume result");
            continue;
        }
        check(!protocol.processStep() && protocol.need == BasicProtocol::NSASLNext && protocol.saslStep() == "final"
                  && protocol.sm.state().send_queue.size() == 2 && protocol.takeOutgoingData().isEmpty(),
              "Inline result applied before SASL verification");
        protocol.setSASLAuthed();
        check(protocol.processStep() && protocol.event == BasicProtocol::ESASLSuccess, "Missing verified success");
        check(!protocol.processStep() && protocol.need == BasicProtocol::NSASLLayer, "Missing layer transition");
        const int expected = mode == Failed ? int(XmlProtocol::ESMResumeFailed) : int(BasicProtocol::EReady);
        check(protocol.processStep() && protocol.event == expected
                  && protocol.sm.takeAckedCount() == 1 && protocol.sm.state().send_queue.size() == 1,
              "Wrong inline resume outcome");
        const auto replay = protocol.takeOutgoingData();
        check(mode == Failed ? replay.isEmpty() : replay.contains("<presence") && !replay.contains("<message"),
              "Incorrect inline replay");
    }
}

static void testBind2()
{
    const auto features = QByteArrayLiteral(
        "<stream:features><authentication xmlns='urn:xmpp:sasl:2'><mechanism>PLAIN</mechanism><inline>"
        "<bind xmlns='urn:xmpp:bind:0'><inline><feature var='urn:xmpp:sm:3'/></inline></bind>"
        "<sm xmlns='urn:xmpp:sm:3'/></inline></authentication></stream:features>");
    enum Mode { Enabled, Failed, Missing, WrongAccount, FixedResource, Resume };
    for (const auto mode : { Enabled, Failed, Missing, WrongAccount, FixedResource, Resume }) {
        CoreProtocol protocol;
        protocol.allowBind2 = mode != FixedResource;
        protocol.sm.state().setEnabled(true);
        if (mode == Resume)
            protocol.sm.state().resumption_id = QStringLiteral("old");
        beginClient(protocol, features);
        check(!protocol.processStep() && protocol.need == BasicProtocol::NSASLFirst, "Missing SASL request");
        protocol.setSASLFirst(QStringLiteral("PLAIN"), "initial");
        check(protocol.processStep() && protocol.event == XmlProtocol::ESend, "Missing authentication");
        const auto wire = protocol.takeOutgoingData();
        if (mode == FixedResource || mode == Resume) {
            check(!wire.contains("<bind ") && wire.contains("<resume ") == (mode == Resume), "Unexpected Bind 2");
            continue;
        }
        check(wire.contains("<bind ") && wire.contains("<enable ") && !wire.contains("desktop"), "Missing Bind 2");
        QByteArray result;
        if (mode == Enabled || mode == WrongAccount)
            result = "<enabled xmlns='urn:xmpp:sm:3' resume='true' id='new'/>";
        if (mode == Failed)
            result = "<failed xmlns='urn:xmpp:sm:3'/>";
        const QByteArray user = mode == WrongAccount ? "other" : "alice";
        protocol.addIncomingData("<success xmlns='urn:xmpp:sasl:2'><authorization-identifier>" + user
                                 + "@example.test/server</authorization-identifier><bound xmlns='urn:xmpp:bind:0'>"
                                 + result + "</bound></success><stream:features/>");
        if (mode == Missing || mode == WrongAccount) {
            check(protocol.processStep() && protocol.event == XmlProtocol::EError && !protocol.sm.isActive(),
                  "Invalid binding activated SM");
            continue;
        }
        check(protocol.processStep() && protocol.event == BasicProtocol::ESASLSuccess, "Bind 2 failed");
        check(!protocol.processStep() && protocol.need == BasicProtocol::NSASLLayer, "Missing layer transition");
        check(protocol.processStep() && protocol.event == BasicProtocol::EFeatures, "Missing post-bind features");
        check(protocol.processStep() && protocol.event == BasicProtocol::EReady && protocol.jid().resource() == "server"
                  && protocol.sm.isActive() == (mode == Enabled) && protocol.takeOutgoingData().isEmpty(),
              "Bind 2 lost assigned resource or repeated negotiation");
    }
}

#ifndef TEST_PRIVATE_QCA
static void testFast()
{
    if (!QCA::isSupported("hmac(sha256)") || !QCA::isSupported("tls"))
        return;
    QCA::TLS tls;
    const auto features = QByteArrayLiteral(
        "<stream:features><authentication xmlns='urn:xmpp:sasl:2'><mechanism>PLAIN</mechanism><inline>"
        "<fast xmlns='urn:xmpp:fast:0'><mechanism>HT-SHA-256-NONE</mechanism></fast>"
        "<sm xmlns='urn:xmpp:sm:3'/></inline></authentication></stream:features>");
    for (bool rejected : { false, true }) {
        CoreProtocol protocol;
        protocol.fastUserAgent = QUuid::createUuid();
        protocol.sm.state().setEnabled(true);
        beginClient(protocol, features);
        check(!protocol.processStep() && protocol.need == BasicProtocol::NSASLFirst && !protocol.prepareFast(&tls),
              "FAST attempted without a token");
        protocol.setSASLFirst(QStringLiteral("PLAIN"), "initial");
        check(protocol.processStep() && protocol.takeOutgoingData().contains("request-token"), "Missing token request");
        protocol.addIncomingData("<success xmlns='urn:xmpp:sasl:2'><authorization-identifier>alice@example.test"
                                 "</authorization-identifier><token xmlns='urn:xmpp:fast:0' token='test-only' "
                                 "expiry='2099-01-01T00:00:00Z'/></success>");
        check(protocol.processStep() && protocol.event == BasicProtocol::ESASLSuccess, "Missing SASL success");
        check(!protocol.processStep() && protocol.need == BasicProtocol::NSASLLayer, "Missing SASL layer");
        const auto stored = protocol.storedFastToken();
        check(protocol.fastTokenChanged && !stored.isEmpty(), "Verified token unavailable for storage");
        protocol.fastTokenChanged = false;
        {
            CoreProtocol fresh;
            fresh.fastUserAgent = QUuid::createUuid();
            check(!fresh.restoreFastToken(stored), "Token crossed account IDs");
            fresh.fastUserAgent = protocol.fastUserAgent;
            check(!fresh.restoreFastToken("bad") && !fresh.restoreFastToken(QByteArray(stored).replace("2099", "2000")),
                  "Malformed or expired credential accepted");
            check(fresh.restoreFastToken(stored), "Failed to restore FAST token");
            fresh.sm.state().setEnabled(true);
            beginClient(fresh, features);
            check(!fresh.processStep() && fresh.need == BasicProtocol::NSASLFirst && fresh.prepareFast(&tls),
                  "Fresh login did not select restored FAST token");
            check(fresh.processStep() && fresh.takeOutgoingData().contains("HT-SHA-256-NONE"), "No fresh FAST");
            fresh.addIncomingData("<failure xmlns='urn:xmpp:sasl:2'/>");
            check(!fresh.processStep() && fresh.need == BasicProtocol::NSASLFirst && fresh.fastTokenChanged
                      && fresh.storedFastToken().isEmpty() && !fresh.prepareFast(&tls),
                  "Revoked credential survived password fallback");
        }
        for (const auto &wrong : { QByteArray(stored).replace("alice@", "bob@"),
                                   QByteArray(stored).replace("HT-SHA-256-NONE", "HT-SHA-256-EXPR") }) {
            CoreProtocol fresh;
            fresh.fastUserAgent = protocol.fastUserAgent;
            check(fresh.restoreFastToken(wrong), "Failed to load test credential");
            fresh.sm.state().setEnabled(true);
            beginClient(fresh, features);
            check(!fresh.processStep() && fresh.need == BasicProtocol::NSASLFirst && !fresh.prepareFast(&tls)
                      && fresh.fastTokenChanged && fresh.storedFastToken().isEmpty(),
                  "Mismatched FAST credential selected");
        }
        protocol.reset();
        protocol.sm.state().setEnabled(true);
        protocol.sm.state().resumption_id = QStringLiteral("old");
        beginClient(protocol, features);
        check(!protocol.processStep() && protocol.need == BasicProtocol::NSASLFirst && protocol.prepareFast(&tls),
              "FAST token not selected on reconnect");
        check(protocol.processStep() && protocol.takeOutgoingData().contains("HT-SHA-256-NONE"), "Missing FAST");
        if (rejected) {
            protocol.addIncomingData("<failure xmlns='urn:xmpp:sasl:2'/>");
            check(!protocol.processStep() && protocol.need == BasicProtocol::NSASLFirst && !protocol.prepareFast(&tls),
                  "Rejected token reused");
        } else {
            protocol.addIncomingData("<success xmlns='urn:xmpp:sasl:2'><additional-data>YmFk</additional-data>"
                                     "<authorization-identifier>alice@example.test/desktop</authorization-identifier>"
                                     "<resumed xmlns='urn:xmpp:sm:3' previd='old' h='0'/></success>");
            check(protocol.processStep() && protocol.event == XmlProtocol::EError
                      && protocol.errorCode == BasicProtocol::ErrAuth && !protocol.sm.isActive(),
                  "Invalid FAST proof resumed a session");
        }
    }
}

#endif

static void testSMAcknowledgements()
{
    StreamManagement sm;
    QDomDocument doc;
    sm.start(QStringLiteral("resume"));
    sm.state().server_last_handled = 0xfffffffeu;
    const auto first = doc.createElement(QStringLiteral("message"));
    const auto second = doc.createElement(QStringLiteral("presence"));
    const auto third = doc.createElement(QStringLiteral("iq"));
    sm.addUnacknowledgedStanza(first);
    sm.addUnacknowledgedStanza(second);
    sm.addUnacknowledgedStanza(third);
    check(!sm.processAcknowledgement(2), "Excess acknowledgement accepted");
    check(sm.state().send_queue.size() == 3 && sm.takeAckedCount() == 0,
          "Invalid acknowledgement modified the queue");
    check(sm.processAcknowledgement(0), "Wrapped acknowledgement rejected");
    check(sm.takeAckedCount() == 2 && sm.state().send_queue.size() == 1, "Wrong wrapped acknowledgement count");
    check(sm.processAcknowledgement(0) && sm.takeAckedCount() == 0, "Duplicate acknowledgement counted twice");
    check(!sm.processAcknowledgement(0xffffffffu), "Stale acknowledgement accepted");
    check(sm.resume(0), "Valid resume rejected");
    check(sm.getUnacknowledgedStanza() == third && sm.getUnacknowledgedStanza().isNull(),
          "Resume did not replay exactly the unacknowledged tail");
    check(sm.processAcknowledgement(1) && sm.takeAckedCount() == 1, "Final acknowledgement lost");
}

static void testSMRawStanzas()
{
    CoreProtocol protocol;
    QDomDocument doc;
    protocol.sm.start(QStringLiteral("raw"));
    protocol.sm.state().server_last_handled = 32;
    // Exact counter mismatch from sending a picture with Psi's Image plugin.
    protocol.sendDirect(QStringLiteral("<message id='raw'><body>Image received.</body>"
                                       "<html xmlns='http://jabber.org/protocol/xhtml-im'>"
                                       "<body xmlns='http://www.w3.org/1999/xhtml'>"
                                       "<img src='data:image/jpeg;base64,/9j/2Q=='/>"
                                       "</body></html></message>"));
    check(protocol.sm.state().send_queue.size() == 1, "Raw image stanza not tracked");
    check(protocol.sm.processAcknowledgement(33) && protocol.sm.takeAckedCount() == 1,
          "Valid acknowledgement for raw image stanza rejected");

    protocol.sendStanza(doc.createElementNS(QStringLiteral("jabber:client"), QStringLiteral("message")));
    protocol.sendDirect(QStringLiteral("<message id='raw2'><body> </body></message>"
                                       "<r xmlns='urn:xmpp:sm:3'/>"
                                       "<a xmlns='urn:xmpp:sm:3' h='0'/>"
                                       "<c:presence xmlns:c='jabber:client' id='p'/>"
                                       "<iq type='get' id='i'><query xmlns='urn:example'/></iq>"
                                       "<message xmlns='urn:example'/>"));
    const auto &queue = protocol.sm.state().send_queue;
    check(queue.size() == 4, "Raw stanza/control frame accounting is wrong");
    check(queue.at(1).attribute(QStringLiteral("id")) == QStringLiteral("raw2")
              && queue.at(1).firstChildElement(QStringLiteral("body")).text() == QStringLiteral(" "),
          "Raw stanza content or queue order lost");
    check(queue.at(2).localName() == QStringLiteral("presence")
              && queue.at(3).localName() == QStringLiteral("iq"),
          "Prefixed or additional raw stanza not tracked");
    protocol.sendDirect(QStringLiteral("<message>"));
    check(queue.size() == 4, "Incomplete XML changed SM counters");
    check(!protocol.sm.processAcknowledgement(38), "Excess ACK accepted after raw stanza");
    check(protocol.sm.processAcknowledgement(37) && queue.isEmpty() && protocol.sm.takeAckedCount() == 4,
          "Mixed typed/raw stanza acknowledgement rejected");
}

static void testSMNegotiation()
{
    const auto features = QByteArrayLiteral("<stream:features><bind xmlns='urn:ietf:params:xml:ns:xmpp-bind'/>"
                                            "<sm xmlns='urn:xmpp:sm:3'/></stream:features>");
    {
        CoreProtocol protocol;
        protocol.setSASLAuthed();
        protocol.sm.state().setEnabled(true);
        beginClient(protocol, features);
        check(protocol.processStep() && protocol.event == XmlProtocol::ESend, "Binding not sent");
        protocol.addIncomingData("<iq type='result' id='bind_1'><bind xmlns='urn:ietf:params:xml:ns:xmpp-bind'>"
                                 "<jid>alice@example.test/desktop</jid></bind></iq>");
        check(protocol.processStep() && protocol.event == XmlProtocol::ESend, "SM enable not sent");
        protocol.addIncomingData("<failed xmlns='urn:xmpp:sm:3'><feature-not-implemented "
                                 "xmlns='urn:ietf:params:xml:ns:xmpp-stanzas'/></failed>");
        check(protocol.processStep() && protocol.event == BasicProtocol::EReady && !protocol.sm.isActive(),
              "SM enable failure did not complete login without SM");
    }
    {
        CoreProtocol protocol;
        protocol.setSASLAuthed();
        protocol.sm.state().setEnabled(true);
        beginClient(protocol, features);
        check(protocol.processStep() && protocol.event == XmlProtocol::ESend, "Binding not sent");
        protocol.addIncomingData("<iq type='result' id='bind_1'><bind xmlns='urn:ietf:params:xml:ns:xmpp-bind'>"
                                 "<jid>alice@example.test/desktop</jid></bind></iq>");
        check(protocol.processStep() && protocol.event == XmlProtocol::ESend, "SM enable not sent");
        protocol.addIncomingData("<enabled xmlns='urn:xmpp:sm:3' resume='true' id='probe'/>");
        check(protocol.processStep() && protocol.event == BasicProtocol::EReady, "SM not ready");
        protocol.takeOutgoingData();
        protocol.requestSMProbe();
        check(protocol.processStep() && protocol.event == XmlProtocol::ESend
                  && protocol.takeOutgoingData().contains("<r ") && protocol.sm.state().send_queue.isEmpty(),
              "Probe must send an uncounted SM request");
        protocol.requestSMProbe();
        check(!protocol.processStep() && protocol.takeOutgoingData().isEmpty(), "Duplicate SM request");
        protocol.addIncomingData("<a xmlns='urn:xmpp:sm:3' h='0'/>");
        check(protocol.processStep() && protocol.event == CoreProtocol::EAck && protocol.sm.takeAckedCount() == 0,
              "Empty queue acknowledgement lost");
        protocol.requestSMProbe();
        check(protocol.processStep() && protocol.event == XmlProtocol::ESend, "Probe after ACK not sent");
    }
    {
        CoreProtocol protocol;
        QDomDocument doc;
        protocol.setSASLAuthed();
        protocol.sm.state().setEnabled(true);
        protocol.sm.state().resumption_id = QStringLiteral("previous");
        protocol.sm.addUnacknowledgedStanza(doc.createElement(QStringLiteral("message")));
        protocol.sm.addUnacknowledgedStanza(doc.createElement(QStringLiteral("presence")));
        beginClient(protocol, features);
        check(protocol.processStep() && protocol.event == XmlProtocol::ESend, "SM resume not sent");
        protocol.addIncomingData("<failed xmlns='urn:xmpp:sm:3' h='1'><item-not-found "
                                 "xmlns='urn:ietf:params:xml:ns:xmpp-stanzas'/></failed>");
        check(protocol.processStep() && protocol.event == XmlProtocol::ESMResumeFailed, "SM resume failure lost");
        check(!protocol.sm.state().isResumption() && protocol.sm.takeAckedCount() == 1
                  && protocol.sm.state().send_queue.size() == 1,
              "Failed resume lost valid acknowledgement or unacknowledged tail");
    }
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
#ifndef TEST_PRIVATE_QCA
    QCA::Initializer init;
    testFast();
#endif
    testBind2();
    testSasl();
    testSasl2();
    testBinding();
    testStream();
    testSMAcknowledgements();
    testSMRawStanzas();
    testSMNegotiation();
    return 0;
}
