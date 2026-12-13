# Third-party components

## Not included: Pianoteq

Pianoteq is proprietary software, © Modartt. This repository and its releases
contain **none** of it - no binaries, presets or other files. You download it
yourself from [modartt.com](https://www.modartt.com/pianoteq) and use it under
Modartt's licence. The preset table (`presets.tsv`) that `tools/export_presets.sh`
builds from your copy is for your own use and is not part of this repository.

## Included

### Schwung plugin API header

`src/host/plugin_api_v1.h` - from [Schwung](https://github.com/charlesvestal/schwung),
MIT licence, © Charles Vestal. Copied verbatim; `scripts/test.sh` checks it
against a Schwung checkout.

### LV2

`src/pianoteq/pianoteq_plugin.c` declares the C structures of the
[LV2](https://lv2plug.in) plugin interface it uses (descriptor, features,
URID map, options, atoms, state) rather than including LV2's headers. LV2 is
ISC-licensed.

## Built by the tools, not shipped

### curl

`tools/activation/build_libs.sh` downloads the [curl](https://curl.se) source
(version and SHA-256 pinned) and builds `libcurl.so.4` for the Move, only for
the one-time licence activation; it is copied to the Move by
`tools/activation/deploy.sh` and can be removed afterwards. curl is under the
[curl licence](https://curl.se/docs/copyright.html) (MIT/X style), © Daniel
Stenberg and contributors.

### Debian packages

The Docker images used for building (`Dockerfile`, `tools/export_presets.sh`,
`tools/activation/deploy.sh`) install Debian packages (cross compilers, OpenSSL
headers, and the libraries the x86-64 Pianoteq standalone needs). They stay in
those images and are not shipped.
