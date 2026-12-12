# XEP implementation audit

Reviewed baseline: `aba03852829870fef8654793c5ba894832ff05b6` (master).
The DOAP is a library capability inventory, not Psi's client compliance list.

## Method

- Read the official XEP revision, including wire elements, business rules and revision changes; compare with implementation and public APIs, not just namespace strings.
- `complete`: all necessary library-side codecs, protocol behavior and reusable helpers are present. Caller-owned UI, history, contact/conversation policy, network/media backends and service-side duties are not failures of the library.
- `partial`: name missing protocol capabilities or reusable helpers. Optional limitations do not automatically make an implementation partial.
- `deprecated`: retained legacy compatibility; not simply the XSF lifecycle status. Do not invent `planned` or `wontfix` without a project decision.
- `xmpp:version` is the XEP document revision, not the namespace suffix or Iris release. `xmpp:since` is the first supporting Iris release and requires separate history evidence.
- An unversioned DOAP entry is preliminary; do not report it as a completed revision audit.
- Record evidence, actual gaps and optional improvements here. Fix implementation defects separately, with targeted tests. Existing test references do not mean tests were run during this docs review.

## Pass 1 — message extensions, file sharing, metadata

### [XEP-0184](https://xmpp.org/extensions/xep-0184.html) — 1.4.0 — complete

Receipt request/received codec and ID accessors. Receipt selection, authorization and tracking are application policy. Historical missing-ID compatibility is retained.

**Evidence / follow-up:** types.cpp: receipt accessors, toStanza/fromStanza. Both wire elements are supported. A malformed received without ID falls back to the stanza ID; callers must provide an ID for valid outgoing receipts. Tighten malformed-input behavior separately.

### [XEP-0301](https://xmpp.org/extensions/xep-0301.html) — 1.0 — complete

RTT packet codec, Unicode-aware sender, sequence recovery, receiver and timed playback. Application supplies consent, clock, routing and display. Sender uses draft-diff mode rather than optional keystroke-timing capture.

**Evidence / follow-up:** xmpp_rtt.h/.cpp, xmpp_rtt_xml.cpp, types.cpp; tests/message/rttcore.cpp, rtt.cpp and rttomemo.cpp. Sender supports insert/erase, new/reset/edit, periodic refresh and bounded send interval. Receiver supports init/cancel and wait with latency shortening; public Packet API permits constructing control and timed packets. No GUI or optional remote cursor renderer required.

### [XEP-0308](https://xmpp.org/extensions/xep-0308.html) — 1.2.1 — complete

Correction target ID codec; application chooses and validates the message being corrected using its conversation history.

**Evidence / follow-up:** types.cpp: setReplaceId, toStanza/fromStanza. The wire extension is a single target ID; sender/last-message eligibility requires history.

### [XEP-0333](https://xmpp.org/extensions/xep-0333.html) — 1.0.0 — complete

Displayed and markable fields, separate from receipts. Application tracks displayed state and chooses the referenced ID. Old received/acknowledged markers are not part of this revision.

**Evidence / follow-up:** types.cpp: markable/displayedMarkerId; tests/message/displayedmarkers.cpp, tests/jingle/displayedmarkers.cpp. Markable only serialized with stanza ID; empty displayed ID not serialized. Generic caps, stanza ID and MUC APIs expose the information needed for target selection.

### [XEP-0334](https://xmpp.org/extensions/xep-0334.html) — 1.0.0 — complete

All four processing hints can be parsed and serialized. Routing and storage enforcement belong to the receiving service/application.

**Evidence / follow-up:** types.cpp: NoPermanentStore, NoStore, NoCopy, Store in both directions. Caller selects suitable flags.

### [XEP-0393](https://xmpp.org/extensions/xep-0393.html) — 1.1.1 — partial

Supports the unstyled opt-out element. No reusable parser for message styling blocks/spans in Iris; rendering belongs to the application.

**Evidence / follow-up:** types.cpp stylingDisabled; tests/message/styling.cpp. The marker alone does not implement the text syntax. A headless parser/tokenizer could provide reusable styling semantics without rendering.

### [XEP-0424](https://xmpp.org/extensions/xep-0424.html) — 0.6.0 — partial

Retraction action ID and store hint supported. Missing typed ordinary retraction reason and non-moderated tombstone fields (ID, timestamp and reason). History updates and age policy belong to the application.

**Evidence / follow-up:** types.cpp setRetraction/toStanza/fromStanza and moderatedRetraction path. Revision 0.6.0 (2026-11-12) includes reason handling; ordinary action only stores ID. Optional tombstone generation is a service responsibility, but consuming archived tombstones is relevant for Iris clients. Add typed ordinary metadata and roundtrip tests.

### [XEP-0426](https://xmpp.org/extensions/xep-0426.html) — 0.3.0 — complete

Code-point indexing and conversion to Qt UTF-16 offsets; grapheme splitting is allowed on receive. Application selects suitable display/selection boundaries.

**Evidence / follow-up:** types.cpp FallbackRange::toUtf16, xmpp_rtt.cpp codePoints/qString; tests/message/replies.cpp and rttcore.cpp. Half-open intervals and surrogate-pair conversion match the specification.

### [XEP-0428](https://xmpp.org/extensions/xep-0428.html) — 0.2.1 — complete

Multiple body/subject fallback ranges, whole-field and empty-element indications, namespace lookup and code-point-to-UTF-16 conversion. Application chooses which fallback to hide.

**Evidence / follow-up:** types.cpp FallbackRange, setFallbacks, bodyFallbacks, toStanza/fromStanza; tests/message/replies.cpp. Empty fallback expands to both whole fields. Follow-up: serializer emits body before subject while schema sequences subject first; add mixed-field regression test and correct ordering. This does not prevent representing the required ranges.

### [XEP-0431](https://xmpp.org/extensions/xep-0431.html) — 0.2.0 — complete

Capability-gated full-text filter in MAM page queries. Search semantics/indexing are server-defined; application consumes results.

**Evidence / follow-up:** xmpp_mamtask.h/.cpp: getBeforePage/getAfterPage fullText, archiveFeatures check, {urn:xmpp:fulltext:0}fulltext form field. XEP is Deferred but implemented; not equivalent to DOAP deprecated.

### [XEP-0444](https://xmpp.org/extensions/xep-0444.html) — 0.2.1 — complete

Reaction set codec including empty-set removal and automatic store hint. Generic disco form APIs expose restrictions; application validates emoji, selects message IDs and maintains reaction state.

**Evidence / follow-up:** types.cpp Message::Reactions, toStanza/fromStanza; generic DiscoItem/XData expose max_reactions_per_user and allowlist. Follow-up: explicit empty-set roundtrip coverage and empty-text behavior. Maintainer decision: do not add per-reaction child namespace checks; existing parent namespace validation is sufficient.

### [XEP-0446](https://xmpp.org/extensions/xep-0446.html) — 0.2.0 — complete

File metadata XML including date, multilingual description, hashes, MIME type, size, name, dimensions, duration and multiple thumbnails. Application obtains metadata and handles safe local filenames.

**Evidence / follow-up:** jingle-file.h/.cpp File::toMetadataXml and parser; tests/jingle/domlifetime.cpp. All named fields have representations. Default MIME behavior and unknown extensions deserve independent tests.

### [XEP-0447](https://xmpp.org/extensions/xep-0447.html) — 0.3.1 — complete

Multiple file-sharing payloads, dispositions, source IDs, URL/Jingle/encrypted/opaque sources and source attachments; existing OOB, SIMS, fallback and hashing APIs allow compatibility messages. Application selects transports and storage.

**Evidence / follow-up:** xmpp_file-sharing.h/.cpp, types.cpp, xmpp_reference.cpp, jingle-file.cpp, httpfileupload.cpp; tests/jingle/domlifetime.cpp and tests/message/simsfallback.cpp. Caller has enough building blocks to compose fallback/SIMS and associate attached sources.

### [XEP-0448](https://xmpp.org/extensions/xep-0448.html) — 0.2.0 — complete

Encrypted source codec, all three specified cipher profiles, random key/IV generation, ciphertext hashing and byte-array/streaming crypto. GCM requires appended tags; streaming GCM input must be seekable. QCA provider availability and final hash verification/commit are caller concerns.

**Evidence / follow-up:** xmpp_file-sharing.h/.cpp: EncryptingDevice, encrypt/decrypt/decryptToDevice, FileSharing::isValid. All three cipher IDs/key/IV lengths; original-size truncation supported. Tagged GCM is recommended wire format; tagless GCM is not supported by current helpers, an optional interoperability limitation. Caller verifies hashes and commits output only after successful finalization. CBC alone does not authenticate bytes.

### [XEP-0453](https://xmpp.org/extensions/xep-0453.html) — 0.1.2 — complete

RDF/XML DOAP project metadata published in the source repository.

**Evidence / follow-up:** iris.doap uses SupportedXep, xep, status, version and note. No invented since values. Submission to XSF software list is a separate publication step.

### [XEP-0461](https://xmpp.org/extensions/xep-0461.html) — 0.2.1 — complete

Reply ID/JID codec, stable IDs and fallback range helpers. Application selects the correct target and composes quoted fallback from history.

**Evidence / follow-up:** types.cpp Message::Reply, setReply, toStanza/fromStanza and fallback helpers; tests/message/replies.cpp. No thread/history GUI required.

## Pass 2 — stream management, discovery, registration and forms

### [XEP-0004](https://xmpp.org/extensions/xep-0004.html) — 2.13.2 — partial

All form and field types, field validation, options and media fields are supported. Multi-item results are read-only; reported field types and multiple values in result cells are lost, and reported/item serialization is missing.

**Evidence / follow-up:** xmpp_xdata.h/.cpp: XData::Field supports the ten field types, required/optional values and basic validation. ReportField only retains label/name; ReportItem is QMap<QString, QString>; fromXml uses one subTagText value per cell. toXml emits fields but not reported/item. Add a lossless result-table model and output support. Presentation and workflow remain caller-owned.

### [XEP-0030](https://xmpp.org/extensions/xep-0030.html) — 2.5.0 — partial

Disco info/items requests, item publication, identities, features, extended forms and capability-node info responses. No reusable responder for disco#items (including an empty result).

**Evidence / follow-up:** xmpp_discoinfotask.cpp, xmpp_tasks.cpp JT_DiscoItems/JT_DiscoPublish/JT_ServInfo, xmpp_discoitem.cpp, client.cpp. JT_ServInfo replies to disco#info only. Generic DiscoInfoTask caching also ignores explicitly requested node when a cached bare entity result exists; review cache scoping. The application owns the contents of its advertised nodes.

### [XEP-0049](https://xmpp.org/extensions/xep-0049.html) — 1.2 — partial

Private XML storage used for legacy bookmarks and roster group delimiters. Missing public generic get/set task for arbitrary application XML namespaces.

**Evidence / follow-up:** xmpp_bookmarkmanager.cpp private XML task is internal; xmpp_tasks.cpp roster delimiter methods hard-code their payload. Generic Task permits manual IQ construction but does not provide a reusable private storage abstraction. Extract a generic task rather than duplicating these two implementations.

### [XEP-0055](https://xmpp.org/extensions/xep-0055.html) — 1.3 — complete

Legacy search field requests/submission and results, plus extended XData search forms. Caller supplies search criteria and consumes results; multi-valued XData result cells have the generic XEP-0004 limitation.

**Evidence / follow-up:** xmpp_tasks.cpp JT_Search::get/set/take, Form and SearchResult. Both legacy and extended search forms are available. The XData result representation limitation is tracked under XEP-0004.

### [XEP-0066](https://xmpp.org/extensions/xep-0066.html) — 1.6 — partial

Message OOB URLs and descriptions supported; no typed jabber:iq:oob request/response task.

**Evidence / follow-up:** types.cpp Message::urlList and message serialization; tests/message/simsfallback.cpp. The separate IQ interaction has not been implemented in the Iris reusable API. File retrieval and user consent are application policy.

### [XEP-0068](https://xmpp.org/extensions/xep-0068.html) — 1.3.0 — partial

Standardized FORM_TYPE and field-name/value representation. Missing validation of repeated or malformed FORM_TYPE fields before interpreting a form.

**Evidence / follow-up:** xmpp_xdata.cpp setFields/fromXml/toXml, registrarType(), findField(). Parser retains the first value of a hidden FORM_TYPE but does not reject duplicate FORM_TYPE fields or multiple conflicting values. Caller selects the actual registered form schema. This is a library validation gap, not a missing registry of every application field.

### [XEP-0077](https://xmpp.org/extensions/xep-0077.html) — 2.4 — partial

Account registration, legacy and XData form submission, password change, removal and registered flag. No typed registration stream-feature detection or out-of-band registration redirect parsing.

**Evidence / follow-up:** xmpp_tasks.cpp JT_Register/JT_UnRegister support standard operations, legacy key, XData and embedded BoB. JT_Register::take has no jabber:x:oob branch; stream feature parsing in protocol.cpp has no registration feature branch. Generic raw feature/XML handling is not a dedicated registration helper.

### [XEP-0078](https://xmpp.org/extensions/xep-0078.html) — 2.5 — deprecated

Legacy non-SASL authentication retained for compatibility with historical servers; superseded by RFC 6120 SASL.

**Evidence / follow-up:** protocol.cpp legacy jabber:iq:auth flow and stream.cpp authentication. Not recommended for new integrations; no claim of modern authentication security for this obsolete extension.

### [XEP-0092](https://xmpp.org/extensions/xep-0092.html) — 1.1 — complete

Software version queries and replies with application-provided name, version and OS information.

**Evidence / follow-up:** xmpp_tasks.cpp JT_ClientVersion and JT_ServInfo; client.cpp version/name/OS getters and setters. No application UI needed.

### [XEP-0115](https://xmpp.org/extensions/xep-0115.html) — 1.6.0 — partial

Capabilities advertisement, discovery, verification and shared cache implemented. Verification does not fully reject invalid duplicate identities/features or malformed FORM_TYPE; identity language is read/written as lang rather than xml:lang.

**Evidence / follow-up:** xmpp_discoitem.cpp capsHash sorts identities/features/forms, checks duplicate form names and field variables; duplicate identities/features are not explicitly rejected, and XData parsing loses malformed FORM_TYPE cardinality. fromDiscoInfoResult/toDiscoInfoResult use lang rather than xml:lang. xmpp_caps.cpp verifies before registration; client.cpp and xmpp_tasks.cpp implement advertisement and caps-node replies. Observation and deferred discovery are application-controlled and do not make support partial. Fix canonicalization/validation and add official verification-vector tests.

### [XEP-0128](https://xmpp.org/extensions/xep-0128.html) — 1.0.1 — complete

Extended disco info forms can be parsed, generated and accessed by registered FORM_TYPE. Applications provide application-specific form data.

**Evidence / follow-up:** xmpp_discoitem.cpp fromDiscoInfoResult/toDiscoInfoResult, registeredExtension, XData registrarType and form APIs. Generic form limitations tracked under XEP-0004/0068.

### [XEP-0138](https://xmpp.org/extensions/xep-0138.html) — 2.1 — deprecated

Legacy zlib stream-compression negotiation and codec retained; XEP is obsolete and not recommended for new deployments.

**Evidence / follow-up:** xmpp-core/protocol.cpp compression feature/negotiation, stream.cpp, compressionhandler.cpp and zlib compressor/decompressor. Zlib is the mandatory algorithm; optional algorithms not required. Legacy status does not mean removed.

### [XEP-0198](https://xmpp.org/extensions/xep-0198.html) — 1.6.3 — partial

SM v3 enable/ack/resume, queue, replay and resumption location implemented. Incomplete failure recovery: failed resume ignores optional h acknowledgement; enable failure does not explicitly continue without SM. Excessive acknowledgement count is not rejected; SASL2/BIND2 inline SM absent.

**Evidence / follow-up:** xmpp-core/sm.cpp processAcknowledgement drains queue until matching h or empty; no protocol error for excess count. protocol.cpp HandleSM handles enabled/resumed/failed, but failed with resumption only clears ID and emits ESMResumeFailed; failed enable lacks explicit fallback. No max lifetime handling found in enabled branch; review resumption expiry policy. Sections 5–9 of XEP-0198. Inline SM depends on SASL2/BIND2; distinguish it from standalone SM in future work. Add lifecycle/ack-boundary tests before production changes.

### [XEP-0199](https://xmpp.org/extensions/xep-0199.html) — 2.0.1 — partial

Incoming ping responder and advertised support. No reusable outgoing XMPP ping task found; whitespace keepalive and SM acknowledgements are not XEP-0199 pings.

**Evidence / follow-up:** xmpp_tasks.cpp JT_PongServer::take and client.cpp feature advertisement. Repository search for urn:xmpp:ping returned these two production references only. Application can construct an IQ manually; add a reusable request task with result/error handling. Peer selection and ping schedule remain caller-owned.

### [XEP-0202](https://xmpp.org/extensions/xep-0202.html) — 2.0 — complete

Entity Time request and response, UTC and timezone-offset conversion.

**Evidence / follow-up:** xmpp_tasks.cpp JT_EntityTime::get/take and JT_ServInfo::take; client.cpp advertises urn:xmpp:time. Corrects erroneous prior mapping to XEP-0319 (Last User Interaction in Presence).

### [XEP-0203](https://xmpp.org/extensions/xep-0203.html) — 2.0 — partial

Modern delay timestamps in message/presence and forwarding; legacy timestamp compatibility. No complete typed delayed-delivery metadata preserving optional sender and reason.

**Evidence / follow-up:** types.cpp Message timestamp serializer emits stamp only and legacy delay, xmpp_tasks.cpp presence timestamps, xmpp_forwarding.cpp forwarded timestamps. Caller owns display and trust policy; an independent metadata object could preserve from and reason where present. Timestamp use itself is implemented.

### [XEP-0221](https://xmpp.org/extensions/xep-0221.html) — 1.0 — complete

Media element codec, dimensions, alternate URI/MIME representations and media-type matching. BoB helper is available for cid references; decoding and presentation are caller responsibilities.

**Evidence / follow-up:** xmpp_xdata.h/.cpp MediaElement, MediaUri, field XML parser/serializer, checkSupport(); xmpp_bitsofbinary.cpp and related tasks. No GUI or generic multimedia decoder needed. Optional dimensions are stored as QSize; independent dimension presence could be improved.

### [XEP-0232](https://xmpp.org/extensions/xep-0232.html) — 0.3 — complete

Software information data form generated for discovery; remote form accessed through CapsManager and generic XData APIs.

**Evidence / follow-up:** client.cpp discoInfo construction populates software/software_version/os/os_version; xmpp_caps.cpp clientName/clientVersion/osVersion accessors. Generic XData supports other registered fields. Deferred XSF lifecycle is not a library implementation status.

### [XEP-0440](https://xmpp.org/extensions/xep-0440.html) — 1.0.0 — complete

Client reads advertised channel-binding types and intersects them with available TLS provider types; configures SASL binding or removes unusable PLUS mechanisms. QCA/provider support is required.

**Evidence / follow-up:** xmpp-core/protocol.cpp parses SASL CB feature; stream.cpp selects default or common type and passes binding bytes to QCA SASL. Without feature, uses legacy default behavior. TLS/SASL providers supply channel binding; no extra GUI needed. Server-side feature advertisement is outside client role.

### Corrected inventory mappings

- XEP-0319 (Last User Interaction in Presence) was erroneously listed as Entity Time. No typed `urn:xmpp:idle:1` support found in the inspected source/search; removed the incorrect DOAP claim. Entity Time is XEP-0202 and is now listed. Revisit idle presence during the presence/MUC audit if other evidence is found.
- XEP-0068 was absent despite existing FORM_TYPE support. Added as partial.
- XEP-0453 0.1.2 confirms the allowed status vocabulary; there is no generic `unsupported` status. Unimplemented XEPs without a maintainer decision about planned/wontfix belong in this audit rather than invented DOAP statuses.

## Remaining passes

- Remaining core/legacy extensions, authentication profiles, CAPTCHA, link-local transport and auxiliary extensions not covered in pass 2.
- PubSub/PEP, MAM and RSM, bookmarks, MUC, presence, vCard and synchronization.
- Encryption, OMEMO (review current and historical revisions separately), SCE, hashing, EME and JET.
- Jingle session negotiation, ICE, DTLS, RTP, SCTP, IBB/S5B, publication, file transfer, and auxiliary data models.
- Check for omitted protocol implementations, including helpers in shared sources; check for duplicate or incorrect XEP mappings.
- Validate RDF/XML with an RDF parser; compare the final set of versioned entries against this document; verify historical introductions only with commit/tag evidence.

At completion every DOAP entry must have an audited version (or explicit reason no revision can be established), justified status, and concrete gap note where applicable.
