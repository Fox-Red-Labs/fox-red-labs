# Upstream sources

Nothing from these projects is stored in this folder. `fetch.sh` gets each one into `upstream/` by exact commit and checks the commit after the fetch. Licenses were read from each upstream's own license file at that commit on 2026-12-13.

| Upstream | Version | URL | Commit | License | License file read |
|---|---|---|---|---|---|
| Opus | 1.5.2 (tag `v1.5.2`) | https://github.com/xiph/opus | `ddbe48383984d56acd9e1ab6a090c54ca6b735a6` | BSD-3-Clause; the patent licenses named in `LICENSE_PLEASE_READ.txt` apply | `COPYING` |
| SpeexDSP | 1.2.1 (tag `SpeexDSP-1.2.1`) | https://github.com/xiph/speexdsp | `1b28a0f61bc31162979e1f26f3981fc3637095c8` | BSD-3-Clause | `COPYING` |
| libebur128 | 1.2.6 (tag `v1.2.6`) | https://github.com/jiixyj/libebur128 | `67b33abe1558160ed76ada1322329b0e9e058b02` | MIT | `COPYING` |
| RNNoise | 0.2 (tag `v0.2`) | https://github.com/xiph/rnnoise | `904a876dce1f9ab8860c0a5000ed151f9f6eef58` | BSD-3-Clause | `COPYING` |
| RNNoise model (weights) | `0b50c45` (the repository's `model_version`) | https://media.xiph.org/rnnoise/models/rnnoise_data-0b50c45.tar.gz | SHA-256 `4ac81c5c0884ec4bd5907026aaae16209b7b76cd9d7f71af582094a2f98f4b43` | The archive carries no license file of its own; it is the weight file the RNNoise repository's `download_model.sh` names | none in the archive |
| CMSIS-DSP | the copy in MCU+ SDK 12.01.00.33 (file headers: revision V1.6.0, March 2019) | installed with the SDK, `source/cmsis/DSP` | not fetched | Apache-2.0 (the `SPDX-License-Identifier: Apache-2.0` line in the headers of the files used) | the file headers; the SDK's `source/cmsis/LICENSE.md` points to the SDK's `docs/manifest.html` |

What this folder keeps of them: `src/rnncfg/config.h` (the `config.h` an RNNoise 0.2 `configure` run writes, with `DISABLE_DEBUG_FLOAT` set), `src/rnncfg/shim/os_support.h` (three macros RNNoise's `vec.h` needs on a build that is not x86), `src/speexcfg/` and `src/opuscfg/` (build options). The generated test data in `src/*_data.h` are test vectors made for this port.

Commit provenance: the Opus commit and the SpeexDSP and RNNoise versions were recorded before this folder was made. The libebur128 commit was not: its tag `v1.2.6` was resolved on 2026-12-13, and the `ebur128.c`, `ebur128.h` and `queue/sys/queue.h` files used for the runs were compared with that commit and are identical. The SpeexDSP files used for the runs (`mdf.c`, `fftwrap.c`, `resample.c`, `smallft.c`, `kiss_fft.c`, `kiss_fftr.c`, the `libspeexdsp` headers and `include/`) were compared with the 1.2.1 release tarball copy and are identical to commit `1b28a0f` apart from build files and test programs. The Opus `celt/`, `silk/`, `src/` and `include/` files used are identical to the upstream commit; the upstream commit has extra build files and tools. All RNNoise files compiled except the float weight file match commit `904a876` plus the model archive.
