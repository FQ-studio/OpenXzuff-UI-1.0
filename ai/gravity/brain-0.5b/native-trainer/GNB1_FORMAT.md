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


## GNB1 version 2 — explicit tensor shapes

GNB1 v2 keeps the 48-byte header and file layout from v1, but sets the
header version field to **2**. The payload record is extended to 64 bytes:

| Field | Type | Meaning |
|---|---:|---|
| name_bytes | u16 | UTF-8 tensor name length, 1..255 |
| dtype | u16 | 1 = little-endian IEEE-754 FP32 |
| rank | u32 | Number of active axes, 1..4 |
| elements | u64 | Scalar element count |
| payload_offset | u64 | Byte offset from the beginning of payload |
| payload_bytes | u64 | Must equal `elements * 4` |
| dims[4] | u64[4] | Active dimensions followed by zero-filled unused dimensions |

### v2 shape invariants

- Every active dimension must be greater than zero.
- Every unused dimension slot must equal zero.
- The checked product of the active dimensions must equal `elements`.
- Dimension multiplication must be checked for u64 overflow before multiplying.
- `payload_bytes` must equal `elements * 4`; bounds and non-overlap checks
  still apply.
- v1 records are not reinterpreted as v2 records. The v1 inspector remains
  separate; use `gravity_gnb_v2_inspect` for version 2.

Example: a matrix with shape `[2, 3]` stores `rank=2`,
`dims=[2, 3, 0, 0]`, and `elements=6`.

### Current implementation and limits

`gravity_gnb_v2_inspect.cpp` implements host-side checks for the v2 header,
record bounds, shape-product consistency, unique names, non-overlapping tensor
ranges, payload checksum, and finite FP32 values. The synthetic regression
suite is `test_gnb1_v2_validation.py`.

This remains an experimental container validator, not a model loader. The
manifest is not yet semantically validated, tensor names are not yet checked
against the Gravity Brain architecture map, and no trained weights or
inference integration are provided. Do not treat a passing container test as
proof that the 0.5B model is trained or executable.


## Gravity Brain 0.5B architecture metadata validation

The separate standard-library tool `gravity_architecture_validator.py` checks a
JSON architecture manifest against `../model_config.json`. Its tensor naming
contract is:

- `token_embedding.weight`
- Per layer `layers.N.attention.{q_proj,k_proj,v_proj,o_proj}.weight`
- Per layer `layers.N.mlp.{gate_proj,up_proj,down_proj}.weight`
- Per layer `layers.N.{input_norm,post_attention_norm}.weight`
- `final_norm.weight`

Expected shapes are derived from the checked-in model configuration:
hidden=1536, query heads=24, KV heads=8, head dimension=64, FFN=4096,
vocabulary=32768, layers=18. Thus K/V projection output width is
`8 * 64 = 512`. Output embeddings are tied to token embeddings, so a
separate `lm_head.weight` is not expected.

This contract contains 164 tensors and exactly 503,373,312 parameters:
one token embedding, nine tensors per decoder layer, and one final norm.
The validator checks missing/unexpected/duplicate names, shapes, GQA and
SwiGLU dimensions, tied embeddings, and declared parameter count.

### Important scope

The architecture validator currently consumes a JSON metadata manifest; it
does not yet extract or cross-check the embedded manifest and tensor table
inside a GNB1 v2 binary. It does not inspect actual tensor values or prove
training/inference. GNB1 v2's current binary tensor dtype code 1 is FP32;
BF16/INT8/INT4 container encodings need separately specified dtype support.
The architecture metadata test suite uses small synthetic manifests and does
not allocate 503 million weights.


## GNB1 v2 binary-to-architecture cross-check

Use `gravity_gnb_architecture_check.py MODEL.gnb` after the C++ container
inspector succeeds. It parses the v2 header and JSON manifest, validates the
manifest against `model_config.json`, then compares every binary tensor
record's UTF-8 name and explicit dimensions with the manifest tensor map.
The manifest must include the architecture fields required by
`gravity_architecture_validator.py`; `tensor_count` is checked when present.

Recommended validation sequence:

```sh
g++ -std=c++20 -O2 gravity_gnb_v2_inspect.cpp -o gravity_gnb_v2_inspect
./gravity_gnb_v2_inspect MODEL.gnb
python3 gravity_gnb_architecture_check.py MODEL.gnb
```

Run the synthetic cross-check regression suite with:

```sh
python3 test_gravity_gnb_architecture_check.py
```

The cross-check deliberately does not load tensor values or allocate model
weights. The C++ inspector remains responsible for the payload checksum,
overlap, bounds, and finite-FP32 checks. A file passing both tools has a
container and metadata map consistent with the configured architecture; this
still does not establish that the weights were trained, are numerically good,
or can execute inference.

## GNB1 v2 streaming checkpoint writer

`gravity_gnb_v2_manifest.py OUTPUT.json` creates the canonical 164-tensor
metadata manifest from `../model_config.json`. It creates metadata only; it
does not create weights.

Supply one little-endian raw FP32 file for every tensor, named exactly
`<tensor-name>.f32` in a tensor directory. For example:
`token_embedding.weight.f32` and
`layers.0.attention.q_proj.weight.f32`. Each file must contain exactly
`product(shape) * 4` bytes. All values must be finite FP32 numbers.

Build the container with:

```sh
python3 gravity_gnb_v2_manifest.py gravity_brain_0.5b_manifest.json
python3 gravity_gnb_v2_write.py gravity_brain_0.5b_manifest.json ./tensor-fp32 Gravity-Brain-0.5B.gnb
g++ -std=c++20 -O2 gravity_gnb_v2_inspect.cpp -o gravity_gnb_v2_inspect
./gravity_gnb_v2_inspect Gravity-Brain-0.5B.gnb
python3 gravity_gnb_architecture_check.py Gravity-Brain-0.5B.gnb
python3 test_gravity_gnb_v2_write.py
```

The writer streams tensor files instead of loading the complete model into
RAM. It writes the 48-byte v2 header, 64-byte tensor records, tensor data,
and FNV-1a 64-bit checksum. The configured 503,373,312 FP32 parameters require
2,013,493,248 bytes of raw weight data (about 1.88 GiB), in addition to
metadata and temporary/output filesystem capacity.

The writer packages supplied weights; it does not initialize, train, or
validate model quality. The regression suite uses tiny synthetic tensors and
is not a trained Gravity Brain checkpoint. The C++ inspector and architecture
cross-check should both pass before treating a produced file as structurally
valid.
