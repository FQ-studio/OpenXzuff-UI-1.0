# Gravity GNB1 Container Format (prototype)

Status: **experimental, not a production model format**.

This document specifies only the GNB1 layout implemented by
`gravity_gnb_inspect.cpp`. It does not claim compatibility with any older
`.gnb` file or with an external Gravity runtime.

## File layout

All integer fields are little-endian. The file is:

```
Header | UTF-8 manifest bytes | payload bytes
```

The packed header is 48 bytes:

| Field | Type | Meaning |
|---|---:|---|
| magic | char[8] | ASCII `GRAVGNB1` |
| version | u32 | Must be 1 |
| header_bytes | u32 | Must be 48 |
| manifest_bytes | u64 | Manifest byte count; maximum 16 MiB |
| tensor_count | u64 | Number of tensor records; maximum 100,000 |
| payload_bytes | u64 | Exact remaining payload byte count |
| payload_fnv1a64 | u64 | FNV-1a 64-bit checksum of the entire payload |

The manifest is currently opaque to the inspector. A future loader must parse
and validate its JSON schema before trusting any names or shapes.

## Payload records

The payload begins with `tensor_count` packed records. Each record is followed
immediately by its UTF-8 tensor name:

| Field | Type | Meaning |
|---|---:|---|
| name_bytes | u16 | Name length, 1..255 |
| dtype | u16 | 1 = little-endian FP32 |
| rank | u32 | 1..4 |
| elements | u64 | Number of scalar elements |
| payload_offset | u64 | Byte offset from the beginning of payload |
| payload_bytes | u64 | Must equal `elements * 4` |

Tensor data is stored at `payload_offset` within the payload. The current
inspector checks basic bounds and the whole-payload checksum. It does **not**
yet validate tensor shape dimensions, duplicate names, overlapping tensor
ranges, alignment, manifest-to-record consistency, NaN/Inf weights, or
architecture-specific tensor names. Do not load untrusted GNB1 files into a
runtime until those checks exist.

## Gravity Brain 0.5B mapping target

The configured model is an 18-layer GQA decoder with hidden size 1536,
24 query heads, 8 KV heads, head dimension 64, FFN size 4096, vocabulary
32768, context 2048, RMSNorm, RoPE, SwiGLU, and tied input/output embeddings.
The current GNB1 inspector does not yet encode or verify this architecture.
A future manifest should carry exact dimensions and a complete tensor-name
map for embeddings, per-layer attention projections, per-layer MLP projections,
normalization scales, and final normalization.

## Compatibility and safety

- GNB1 is a new experimental format identifier, not a synonym for every
  historical `.gnb` file.
- The inspector is host-side metadata validation only; it does not allocate
  CUDA memory, load model weights, tokenize prompts, or execute inference.
- No trained Gravity Brain 0.5B checkpoint or tokenizer is included here.
- A format version change must use a new version number and explicit migration
  or conversion code. Never silently reinterpret an unknown version.
