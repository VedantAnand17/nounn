# nounn-qwen-asr

The Linux x64 worker uses the existing static sherpa-onnx 2.0.4 C API, ONNX Runtime 1.28.2 CPU provider and Silero VAD.
It requires the same native SDK, header, VAD and Blood audio dependency as `nounn-asr`.
Run these commands from the repository root with those dependencies already installed.
The model's pins are its entries in [models.json](../../core/models/models.json) and [archive-policy.json](../../core/models/archive-policy.json).

```sh
q=native/qwen_asr
id=qwen3-asr-0.6b-int8
model=$(jq -c --arg id "$id" '.. | objects | select(.id? == $id)' core/models/models.json)
root=$(printf '%s' "$model" | jq -r .archive_root)
archive="$q/build/$root.tar.bz2"
mkdir -p "$q/build"
gh-axi release download asr-models -R k2-fsa/sherpa-onnx --pattern "$root.tar.bz2" --dir "$q/build"
printf '%s  %s\n' "$(printf '%s' "$model" | jq -r .download.sha256)" "$archive" | sha256sum --check - &&
tar -xjf "$archive" -C "$q/build" --no-same-owner --no-same-permissions \
    "$root/conv_frontend.onnx" "$root/encoder.int8.onnx" "$root/decoder.int8.onnx" "$root/tokenizer" &&
blood build nounn.qwen_asr.main -o nounn-qwen-asr &&
python3 "$q/smoke.py" ./nounn-qwen-asr "$q/build/$root"
```

The smoke test sends 997-sample PCM chunks, checks every session ID, tests duplicate Finish, checks silence and reaps the child after EOF.
It prints raw strings, compares normalized words with the fixture references and includes IPC and VAD in the timings.
The first load includes process startup.
Subsequent loads reuse the model.

## Other native runtimes checked on 2026-12-29

[predict-woo/qwen3-asr.cpp](https://github.com/predict-woo/qwen3-asr.cpp) is MIT and documents GGML Q8_0 and F16 conversion for 0.6B.
Its primary published benchmarks use Apple Metal.
[llama.cpp](https://github.com/ggml-org/llama.cpp) is MIT and supports Qwen audio via libmtmd with a matching audio projector.
The [upstream template change](https://github.com/ggml-org/llama.cpp/pull/32571) separates the language marker from the transcript.
Neither path runs in this worker.

The table records publisher metadata only.
Only the sherpa ONNX archive was downloaded and hashed locally.
The GGUF pairs are Apache-2.0 and total 1,019,142,080 bytes for 0.6B or 2,520,744,608 bytes for 1.7B.
These totals exclude KV cache, working buffers, driver allocations and desktop use.
Neither pair has a measured 4 GiB fit here.

| Artifact | Bytes | SHA-256 |
| --- | ---: | --- |
| [llama.cpp b13792 Linux x64 Vulkan](https://github.com/ggml-org/llama.cpp/releases/download/b13792/llama-b13792-bin-ubuntu-vulkan-x64.tar.gz) | 33064020 | `1dd2989e86cff8376f7bfa9a037258a86c8c753703b320df6c3185f167ab847c` |
| [0.6B Q8_0](https://huggingface.co/ggml-org/Qwen3-ASR-0.6B-GGUF/resolve/b98bf4381df3b400b929dcaff0dc83b6dafe221b/Qwen3-ASR-0.6B-Q8_0.gguf) | 804749536 | `05c9e10cecb37f6fc0cac0e786195dba82f12c15021f0b8a09473dbf3b6f090d` |
| [0.6B Q8_0 projector](https://huggingface.co/ggml-org/Qwen3-ASR-0.6B-GGUF/resolve/b98bf4381df3b400b929dcaff0dc83b6dafe221b/mmproj-Qwen3-ASR-0.6B-Q8_0.gguf) | 214392544 | `3b5e371a03e7d14bc1b5a66f38ff3c5eec3a99b3f96deb72b3814da9adafb16d` |
| [1.7B Q8_0](https://huggingface.co/ggml-org/Qwen3-ASR-1.7B-GGUF/resolve/3b2c29585c2180452ccb14d3b6b58127f352400d/Qwen3-ASR-1.7B-Q8_0.gguf) | 2165035232 | `cd5f5ce9d7c9c03ff47d54d7f2726e63a39e61e3001640c5d08b6e4d3aed1e6d` |
| [1.7B Q8_0 projector](https://huggingface.co/ggml-org/Qwen3-ASR-1.7B-GGUF/resolve/3b2c29585c2180452ccb14d3b6b58127f352400d/mmproj-Qwen3-ASR-1.7B-Q8_0.gguf) | 355709376 | `24eaf9a96fa94fe36ed0c1de68d44cccdb3f2229ee614e5b1b5bab951bc37883` |

## Local smoke result on 2026-12-29

On the Ryzen 7 6800H, four CPU threads, cold startup through Ready took 4,173.672 ms.
All six model files showed zero resident pages in `fincore` before launch.
The six fixture sessions took 2,628.797 ms for 7.575 s of PCM (0.34704 RTF), excluding load.
Linux `wait4` reported peak RSS of 1,456,352 KiB.
The RTX 3050 Laptop showed no allocation by the worker at 50 ms sampling intervals.
A different GPU process was active during part of this run.
The worker exited with status 0 on EOF and was reaped.
The first run immediately after extraction took 6,605.432 ms to reach Ready, illustrating startup variance.

| Fixture | Decode ms | RTF | Exact Text |
| --- | ---: | ---: | --- |
| hello_en | 602.751 | 0.48806 | `Hello, world.` |
| two_utterances | 1009.345 | 0.30867 | `Hello, world. Hello world.` |
| silence | 3.247 | 0.00649 | `""` |
| tone | 0.780 | 0.00780 | `""` |
| clipped | 529.278 | 0.42856 | `Hello, world.` |
| 48k_stereo | 483.396 | 0.39141 | `Hello, world.` |

Two of six strings matched byte for byte.
All six matched after case folding and punctuation removal, with zero word errors across ten reference words.
This small set repeats one English phrase and cannot establish general accuracy.
