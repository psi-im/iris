# Live stanza protocol regressions

Small end-to-end XMPP cases belong here when they need a real client stream
and server-mediated delivery (namespace inheritance, XML attributes, extension
round-trips, IQ routing). Use local unit tests for pure codecs, hash vectors
and input validation. Encryption and Jingle media lifecycle retain their
specialized fixtures.

The existing `jinglepub-prosody.yml` workflow builds both executables against
one Iris library and runs them against the same disposable loopback Prosody.
The generic suite runs on every PR/master CI and uses its own two test
accounts. The existing JinglePub cases share the job, but are built and run
only on relevant changes or manual dispatch.

Add a named function to the `cases` array in `client.cpp`. Each receives
two authenticated Clients. Use public Iris APIs, unique test stanza IDs,
scoped signal connections and bounded `waitFor` deadlines. Check both the
typed result and relevant namespace URIs/attributes in the received stanza
where appropriate. Do not compare literal prefixes or serialized whitespace.
No external service, sleeps, or production accounts are required.

Build with the existing integration CMake entry point:

```sh
cmake -S tests/integration/jinglepub-prosody -B build-prosody -G Ninja
cmake --build build-prosody --target iris_stanza_prosody_client
```

With the CI Prosody configuration running locally on 127.0.0.1:5222 and
two disposable registered accounts:

```sh
./build-prosody/iris_stanza_prosody_client protocol01@localhost/alice ci-pass-protocol01 protocol02@localhost/bob ci-pass-protocol02
```

Initial cases: localized message bodies, origin ID, receipts, chat state and
processing hints; disco identity namespace and advertised caps hash. CI
reports each case name and fails on a timeout or a failed assertion.

The localized disco case checks existing Iris parsing against two fixed input
forms (standard xml:lang and legacy lang), then performs a live disco request
with a nonempty identity language. It reports the outgoing/incoming XML and
caps hashes. QXmlStreamReader independently checks the attribute spelling;
DISCO_LANGUAGE_STANDARD_WIRE is a diagnostic, not a conformance gate for
this infrastructure PR. Identity and hash mismatches remain test failures.
Client XML traces are stream fragments, not byte-for-byte network captures.
