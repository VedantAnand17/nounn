# Third-party notices

Ship this file, [the license texts](docs/licenses/), the three Blood distribution notices and ONNX Runtime's third-party notices with releases.
The [native pins](tools/native-pins.json) identify the build inputs and the SHA-256 of every extracted static library on each target.
Run `python3 tools/fetch-native` with Python 3.10+, curl 7.84+ and libarchive with bzip2 support.
The Ubuntu and macOS workflows use `--ci-assets` to stage additional release inputs under `vendor/native/`.

## Build inputs

| Component | License | SHA-256 |
| --- | --- | --- |
| [miniaudio 0.11.26](https://raw.githubusercontent.com/mackron/miniaudio/0.11.26/miniaudio.h) | MIT-0 | `6b376c7fbb1352ba1e0e432ab66069b335ea9405e45cb6c30b97ef0f3c9c3e0e` |
| [sherpa-onnx 2.0.4 C API](https://raw.githubusercontent.com/k2-fsa/sherpa-onnx/v2.0.4/sherpa-onnx/c-api/c-api.h) | Apache-2.0 | `584fab7e0a2e5efc2655fcf181f5949bf2fb506fbec0994c042cdf57b3ed277b` |
| [Silero VAD, asr-models](https://github.com/k2-fsa/sherpa-onnx/releases/download/asr-models/silero_vad.onnx) | MIT | `9e2449e1087496d8d4caba907f23e0bd3f78d91fa552479bb9c23ac09cbb1fd6` |
| [sherpa-onnx 2.0.4 linux-x64](https://github.com/k2-fsa/sherpa-onnx/releases/download/v2.0.4/sherpa-onnx-v2.0.4-linux-x64-static-lib.tar.bz2) | Apache-2.0 | `26b2dcc7d07885bf3d0662c656bd6f8bdd24f83dad024fead68b1571aba052ed` |
| [sherpa-onnx 2.0.4 linux-arm64](https://github.com/k2-fsa/sherpa-onnx/releases/download/v2.0.4/sherpa-onnx-v2.0.4-linux-aarch64-static-lib.tar.bz2) | Apache-2.0 | `c0bf26fb6bee71201992fed8b331d5788041f95c5a38697f10d4926787502916` |
| [sherpa-onnx 2.0.4 macos-arm64](https://github.com/k2-fsa/sherpa-onnx/releases/download/v2.0.4/sherpa-onnx-v2.0.4-osx-arm64-static-lib.tar.bz2) | Apache-2.0 | `9ad41dac6b0dec78a6750a494eb596c9eadce91e0f232bfe1b361b1ced7cd25e` |
| [sherpa-onnx 2.0.4 windows-x64](https://github.com/k2-fsa/sherpa-onnx/releases/download/v2.0.4/sherpa-onnx-v2.0.4-win-x64-static-MD-Release-lib.tar.bz2) | Apache-2.0 | `c9afb449c896c823fe29fb46d1a7e05fb064258547b3496ad227fad9f8ddaf07` |
| [Blood 0.0.28 installer](https://raw.githubusercontent.com/anomalyco/blood/v0.0.28/tools/install/install.sh) | MIT | `29e42b571c5a519500dd65a94a285d20ade25f9a953f78c935f139309b526251` |
| [Blood 0.0.28 Linux x64](https://github.com/anomalyco/blood/releases/download/v0.0.28/blood-0.0.28-linux-x86_64.tar.gz) | MIT | `6722f48ec0407017595c0539682077132385607710f1657e3766884a6483365b` |
| [Blood 0.0.28 macOS arm64](https://github.com/anomalyco/blood/releases/download/v0.0.28/blood-0.0.28-macos-arm64.tar.gz) | MIT | `67037f4b13d6e8eacfd9f320dac2a02f9f6fe393263bed06d02ba281db2d9ee1` |
| [wgpu-native 29.0.1.1 Linux x64](https://github.com/gfx-rs/wgpu-native/releases/download/v29.0.1.1/wgpu-linux-x86_64-release.zip) | MIT or Apache-2.0 | `95a4d90c071005a98d03eab348beaa6b07e16eb00d1dcdb9f8348f75eb97ec5a` |
| [whisper.cpp 1.9.6](https://github.com/ggml-org/whisper.cpp/archive/refs/tags/v1.9.6.tar.gz) | MIT | `7ab15dc88022d2425ad94dcffd8abbf1b6d7018089b4e48d6b40780738e0b445` |
| [SPIRV-Headers, Vulkan SDK 1.4.341.0](https://github.com/KhronosGroup/SPIRV-Headers/archive/refs/tags/vulkan-sdk-1.4.341.0.tar.gz) | [MIT, Khronos wording](docs/licenses/spirv-headers.txt) | `cab0a654c4917e16367483296b44cdb1d614e3120c721beafcd37e3a8580486c` |
| [libarchive 3.8.12, macOS](https://github.com/libarchive/libarchive/releases/download/v3.8.12/libarchive-3.8.12.tar.gz) | [BSD-2-Clause and component terms](docs/licenses/libarchive.txt) | `6f7a14d9988277aa115ef9b6c83a4aaae8e0ff0aa5861ed1e743dbd81f4d7454` |
| [Silero VAD 6.2.0, ggml](https://huggingface.co/ggml-org/whisper-vad/resolve/9ffd54a1e1ee413ddf265af9913beaf518d1639b/ggml-silero-v6.2.0.bin) | MIT | `2aa269b785eeb53a82983a20501ddf7c1d9c48e33ab63a41391ac6c9f7fb6987` |
| [ONNX Runtime 1.28.2 notices](https://raw.githubusercontent.com/microsoft/onnxruntime/v1.28.2/ThirdPartyNotices.txt) | Per component | `0e07b95f3a8d6230037707c5c4a2b554d12c4cb67369669ac255635528ffcee2` |

[Miniaudio](https://github.com/mackron/miniaudio/blob/0.11.26/LICENSE) is copyright 2025 David Reid.
Nounn uses the MIT No Attribution option.
The sherpa-onnx C API is copyright (c) 2023 Xiaomi Corporation.
The [Apache License 2.0](docs/licenses/Apache-2.0.txt) covers sherpa-onnx and the Apache-licensed components below.
The C++ API and PortAudio archives are skipped.
The [Whisper pins](native/whisper/pins.json) fix the inputs of `native/whisper/build-native`, which builds whisper.cpp from source, with its Vulkan backend on Linux and Windows and its Metal backend on macOS.
On Linux and Windows it takes the Vulkan headers (Apache-2.0 or MIT) and the shader compiler from the build system, and the finished program loads the system's Vulkan loader.
On macOS it also patches where ggml looks for its compiled shaders, which `Nounn.app` carries as `default.metallib`.
The Windows ZIP also carries unmodified [Visual C++ runtime libraries](packaging/windows/msvc-runtime.txt), which are Distributable Code of Microsoft Visual Studio.

## Models

Credit NVIDIA in About for [Parakeet TDT 0.6B v2](https://huggingface.co/nvidia/parakeet-tdt-0.6b-v2) and [v3](https://huggingface.co/nvidia/parakeet-tdt-0.6b-v3).
Both are licensed under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).
The [sherpa-onnx project](https://github.com/k2-fsa/sherpa-onnx/releases/tag/asr-models) converted them to ONNX and quantized them to int8.
Nounn makes no further changes to the weights.
Record any future changes here and in About.

[Moonshine Tiny English](https://huggingface.co/UsefulSensors/moonshine-tiny) uses the MIT terms in section 1 of the archive's license.
The bundled [Silero VAD](https://github.com/snakers4/silero-vad/blob/master/LICENSE) and Moonshine copyright notices and MIT terms appear below.

| Download | License | SHA-256 |
| --- | --- | --- |
| [Parakeet v3](https://github.com/k2-fsa/sherpa-onnx/releases/download/asr-models/sherpa-onnx-nemo-parakeet-tdt-0.6b-v3-int8.tar.bz2) | CC-BY-4.0 | `45894326b0394a80b928be7f80dad937e94275acd0ebbd8de356c95f4d539f9d` |
| [Parakeet v2](https://github.com/k2-fsa/sherpa-onnx/releases/download/asr-models/sherpa-onnx-nemo-parakeet-tdt-0.6b-v2-int8.tar.bz2) | CC-BY-4.0 | `32138e576b4f074155bb3c51f3a7c242c741948b5fce2c6e670cfbf43ccd4775` |
| [Moonshine Tiny](https://github.com/k2-fsa/sherpa-onnx/releases/download/asr-models/sherpa-onnx-moonshine-tiny-en-quantized-2026-02-27.tar.bz2) | MIT | `9ec31b342d8fa3240c3b81b8f82e1cf7e3ac467c93ca5a999b741d5887164f8d` |
| [Whisper base](https://huggingface.co/ggerganov/whisper.cpp/resolve/5359861c739e955e79d9a303bcbc70fb988958b1/ggml-base.en-q5_1.bin) | MIT | `4baf70dd0d7c4247ba2b81fafd9c01005ac77c2f9ef064e00dcf195d0e2fdd2f` |
| [Whisper small](https://huggingface.co/ggerganov/whisper.cpp/resolve/5359861c739e955e79d9a303bcbc70fb988958b1/ggml-small.en-q5_1.bin) | MIT | `bfdff4894dcb76bbf647d56263ea2a96645423f1669176f4844a1bf8e478ad30` |
| [Whisper large turbo](https://huggingface.co/ggerganov/whisper.cpp/resolve/5359861c739e955e79d9a303bcbc70fb988958b1/ggml-large-v3-turbo-q5_0.bin) | MIT | `394221709cd5ad1f40c46e6031ca61bce88931e6e088c188294c6d5a55ffa7e2` |
| [Qwen3-ASR 0.6B](https://github.com/k2-fsa/sherpa-onnx/releases/download/asr-models/sherpa-onnx-qwen3-asr-0.6B-int8-2026-03-25.tar.bz2) | Apache-2.0 | `393f8a14e2f5fb96746aaab342997a40641001fbd5bf9592a080a8329178ee96` |

The [archive policy](core/models/archive-policy.json) counts the root, required files and all skipped entries.
Both Parakeet encoders reference the external file `encoder.int8.weights`.
Include it alongside the ONNX files when creating the C5 catalog.

The [Whisper weights](https://github.com/openai/whisper/blob/main/LICENSE) and [whisper.cpp v1.9.6](https://github.com/ggml-org/whisper.cpp/blob/v1.9.6/LICENSE) use the MIT terms below.
Nounn downloads the ggml conversions that the whisper.cpp authors publish and changes nothing in them.

[Qwen3-ASR 0.6B](https://huggingface.co/Qwen/Qwen3-ASR-0.6B) is made by the Qwen team at Alibaba Cloud and licensed under the [Apache License 2.0](docs/licenses/Apache-2.0.txt).
Its [ONNX conversion](https://modelscope.cn/models/zengshuishui/Qwen3-ASR-onnx) and [exporter](https://github.com/Wasser1462/Qwen3-ASR-onnx) use the same license.
The sherpa-onnx project quantized it to int8, and Nounn makes no further changes.

[Familjen Grotesk](https://github.com/Familjen-Sthlm/Familjen-Grotesk) is copyright 2021 The Familjen Grotesk Project Authors and licensed under the [SIL Open Font License 1.1](docs/licenses/familjen-grotesk.txt).
`ui/fonts` holds three fixed weights instanced from the variable font with fontTools.

## Blood and native dependencies

The [Blood 0.0.28 distribution](https://github.com/anomalyco/blood/releases/tag/v0.0.28) includes its runtime, Unicode data and third-party notices.
Ship the following files verbatim from the distribution root, staged under `vendor/native/blood/` in CI.

| File | SHA-256 |
| --- | --- |
| `LICENSE` | `b1fe69afe2f6fe0884efc8936dab69bbdf3a319b3828a965ee1304fbd6a60021` |
| `THIRD-PARTY-NOTICES.md` | `64e61d840d0c7d7ed629eccf392f2845a9e1ab32f03d3ea94bc3eb0575fc179d` |
| `UNICODE-LICENSE.txt` | `e7a93b009565cfce55919a381437ac4db883e9da2126fa28b91d12732bc53d96` |

The following versions and upstream input hashes come from [sherpa-onnx 2.0.4 build definitions](https://github.com/k2-fsa/sherpa-onnx/tree/v2.0.4/cmake) and [kaldifst's OpenFst definition](https://github.com/k2-fsa/kaldifst/blob/v1.9.2/cmake/openfst.cmake).
The ONNX Runtime entry refers to the Linux x64 static build.
Ship `vendor/native/ThirdPartyNotices.txt` from ONNX Runtime in addition to the Microsoft MIT notice.

| Dependency | License | Upstream SHA-256 |
| --- | --- | --- |
| [ONNX Runtime 1.28.2](https://github.com/csukuangfj/onnxruntime-libs/releases/download/v1.28.2/onnxruntime-linux-x64-static_lib-1.28.2-glibc2_17.zip) | MIT | `2dada92465b40a16fb5011956d93eaf90e3091cf621a953e5371a5e6a687794e` |
| [kaldi-decoder 0.6.5](https://github.com/k2-fsa/kaldi-decoder/archive/refs/tags/v0.6.5.tar.gz) | Apache-2.0 | `05ff4b0350eb6e18f670d0c78903b3c5dab436e4321dffd90ef14f26ea6d7c85` |
| [kaldi-hmm-gmm 1.4.0](https://github.com/csukuangfj/kaldi-hmm-gmm/archive/refs/tags/v1.4.0.tar.gz) | Apache-2.0 | `8bf0e2e13fe9f2a8d24ac6cc8ec74baba2e7d97dbe75da6b2733b0733b02d59b` |
| [kaldi_native_io 1.23.2](https://github.com/csukuangfj/kaldi_native_io/archive/refs/tags/v1.23.2.tar.gz) | Apache-2.0 | `8c0eadd3aa2d9cafe62e82c2e3075a57bc41cac7e83f9553671413f07b070426` |
| [kaldi-native-fbank 1.23.3](https://github.com/csukuangfj/kaldi-native-fbank/archive/refs/tags/v1.23.3.tar.gz) | Apache-2.0 | `1f14b426da8701b6e14acf6c72e7517f42710d7239dc2868e6610b8fc46ae4b0` |
| [kaldifst 1.9.2](https://github.com/k2-fsa/kaldifst/archive/refs/tags/v1.9.2.tar.gz) | Apache-2.0 | `8007cfde794f6c5e287d0e5e22753c1cf3503c9b02512fbcd6dc5d75e5b41fa2` |
| [OpenFst 1.8.5-2026-11-21](https://github.com/csukuangfj/openfst/archive/refs/tags/v1.8.5-2026-11-21.tar.gz) | Apache-2.0 | `9ea090fd9b17cf4edfbc47ab49f0645d1b70eb48cd21047c1897509c379a9ef1` |
| [simple-sentencepiece 0.7](https://github.com/pkufool/simple-sentencepiece/archive/refs/tags/v0.7.tar.gz) | Apache-2.0 | `1748a822060a35baa9f6609f84efc8eb54dc0e74b9ece3d82367b7119fdc75af` |
| [KISS FFT febd4cae](https://github.com/mborgerding/kissfft/archive/febd4caeed32e33ad8b2e0bb5ea77542c40f18ec.zip) | [BSD-3-Clause](docs/licenses/kissfft.txt) | `497103e664168ebe39580b757adbe616f6cf85a16572af581ca7bc42d0ab13fd` |
| [utf8proc 2.12.0](https://github.com/JuliaStrings/utf8proc/archive/refs/tags/v2.12.0.tar.gz) | [MIT and Unicode](docs/licenses/utf8proc.md) | `f564011d38b2888d583d510b08e69ffa15aa117155db1b9b49ef1dfe1fa25111` |

OpenFst is copyright 2005-2026 Google LLC.
Individual Kaldi contributors or their employers own their contributions as recorded in the upstream Git histories.

On macOS `os/net/build-native` builds libarchive from its [pin](os/net/pins.json) with bzip2 support only.
The app contains that static library and links macOS for everything else.

The following system libraries were present on the Ubuntu x64 inventory host.
Distribution builds must audit their actual link inputs, including transitive libraries and any bundled C or C++ runtime, and ship the corresponding notices.

| System library | License | Host SHA-256 |
| --- | --- | --- |
| libarchive 3.8.5 | [BSD-2-Clause and component terms](docs/licenses/libarchive.txt) | `f02755f23fb9c403961271087db8d133aa45660d63aed6f7302e093e2ea43ad2` |
| bzip2 1.0.8 | [bzip2](docs/licenses/bzip2.txt) | `7138aeb748f73c150b1d34d67de69139a441910cd7b269076ba3c8b986dea9a7` |

`os/update/csrc/tweet_curve.h` and `tweet_sha512.h` carry the signature verification part of [TweetNaCl 20140427](https://tweetnacl.cr.yp.to/20140427/tweetnacl.c), and `ed25519.c` adapts its `crypto_sign_open`.
TweetNaCl is in the public domain and is by Daniel J. Bernstein, Bernard van Gastel, Wesley Janssen, Tanja Lange, Peter Schwabe and Sjaak Smetsers.
The SHA-256 of the upstream file is `02e65bc3013ff2168983365e55906bc783c4c7e0a60d8100f17bb303a17175c4`.

Blood's `bsqlite` implements the SQLite file format in Blood.
[SQLite](https://sqlite.org/copyright.html) itself is in the public domain.
No native SQLite library is bundled here.

## MIT license and copyright notices

- Silero VAD, Copyright (c) 2020-present Silero Team
- Moonshine Tiny English, Copyright (c) 2025 Useful Sensors, Inc. (dba Moonshine AI)
- Blood, Copyright (c) 2026 Anomaly
- ONNX Runtime, Copyright (c) Microsoft Corporation
- wgpu-native, Copyright (c) 2021 The gfx-rs developers
- Whisper, Copyright (c) 2022 OpenAI
- whisper.cpp, Copyright (c) 2023-2026 The ggml authors

```text
MIT License

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```
