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

**Evidence / follow-up:** types.cpp Message::Reactions, toStanza/fromStanza; generic DiscoItem/XData expose max_reactions_per_user and allowlist. Follow-up: validate reaction child namespace and empty text; explicit empty-set roundtrip coverage.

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

## Remaining passes

- Core streams, discovery/capabilities, authentication, legacy transports, registration and forms.
- PubSub/PEP, MAM and RSM, bookmarks, MUC, presence, vCard and synchronization.
- Encryption, OMEMO (review current and historical revisions separately), SCE, hashing, EME and JET.
- Jingle session negotiation, ICE, DTLS, RTP, SCTP, IBB/S5B, publication, file transfer, and auxiliary data models.
- Check for omitted protocol implementations, including helpers in shared sources; check for duplicate or incorrect XEP mappings.
- Validate RDF/XML with an RDF parser; compare the final set of versioned entries against this document; verify historical introductions only with commit/tag evidence.

At completion every DOAP entry must have an audited version (or explicit reason no revision can be established), justified status, and concrete gap note where applicable.
