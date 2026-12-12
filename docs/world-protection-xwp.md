# Xzuff World Protection (XWP) — initial contract

XWP is the first host-testable policy layer for OpenXzuff World packages.
It is native C++ and is intended for the World Manager, package importer,
File Manager and LuaX Runtime bindings.

## World identity and Volt manifest

Every World has its own UUID. A copied World receives a new UUID and keeps
Original_UUID pointing to the first/original World UUID. Copying a copy does
not replace that root identity.

Illustrative manifest.v:

    World_UUID : "33333333-3333-4333-8333-333333333333"
    Creator_UUID : "11111111-1111-4111-8111-111111111111"
    Original_UUID : "22222222-2222-4222-8222-222222222222"
    Mode : Creative
    Status : Copy
    Coordinates : x : 12 y : 12 z : 16
    Signature : "..."
    end()

The C++ contract currently models parsed manifest fields. A Volt parser and
canonical serializer are a separate integration milestone. Signatures must
cover a deterministic canonical representation, excluding the signature field.

## Import decision

The importer must fail closed:
1. Validate UUIDs and required fields.
2. Verify the creator digital signature.
3. Check a creator-signed import policy or recipient-specific grant.
4. Import only when all checks pass.

Status Copy is provenance information, not proof of infringement. A copy may
be imported when the creator authorizes it. Unauthorized copies return
ImportResult::Unauthorized.

## Protected metadata

A creator UUID string alone is not authentication. The creator identity must
be authenticated cryptographically. can_edit_manifest is only the
creator-authentication gate for ordinary metadata editing. World UUID,
Original UUID, creator identity and signature are system-managed and must
not be editable through a text editor. Changes require a trusted World
Manager operation and a new signature.

## Cross-platform enforcement

Windows, macOS, Linux and Android cannot be forced to honor OpenXzuff file
permissions. Each platform needs an XWP-compatible importer/runtime. If a
World is distributed as plaintext, users can still copy or modify its data.
For stronger confidentiality, a later package format must encrypt World
payloads and release decryption keys only to authorized recipients/devices.

A raw filesystem copy cannot silently rewrite manifest.v on another OS.
OpenXzuff can mark copies made through its own copy/import/export services.
Copies made outside those services are detected through signature and
authorization checks at import time, not by assuming the file changed itself.

## Current implementation boundary

This milestone supplies the C++ policy contract and host tests. It does not
yet implement public-key cryptography, key storage, Volt parsing, package
encryption, a GUI importer, or kernel/filesystem enforcement. Those are
required before XWP can be called production-grade protection.
