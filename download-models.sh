#!/bin/sh
set -eu

usage() {
    cat <<'HELP'
Usage: ./download-models.sh [all | MODEL ...]
Download optional GGUF proofreading models into models/.
Default selection (92.6 GB):
  qwen35b   Qwen3.5-35B-A3B                22.02 GB
  gemma26b  Gemma 4 26B-A4B IT             16.95 GB
  qwen30b   Qwen3-30B-A3B-Instruct-2507    18.56 GB
  qwen27b   Qwen3.5-27B                    16.74 GB
  gemma31b  Gemma 4 31B IT                 18.32 GB
Additional models available by name or with "all" (108.1 GB total):
  qwen4b    Qwen3-4B-Instruct-2507          2.50 GB
  qwen9b    Qwen3.5-9B                      5.68 GB
  gemma12b  Gemma 3 12B IT                  7.30 GB
Run again to resume interrupted downloads and skip verified files.
HELP
}

case "${1-}" in
    -h|--help) usage; exit 0 ;;
    all) [ "$#" -eq 1 ] || { usage >&2; exit 2; }
         set -- qwen35b gemma26b qwen30b qwen27b gemma31b qwen4b qwen9b gemma12b ;;
esac
if [ "$#" -eq 0 ]; then
    set -- qwen35b gemma26b qwen30b qwen27b gemma31b
fi
for model do
    case "$model" in
        qwen35b|gemma26b|qwen30b|qwen27b|gemma31b|qwen4b|qwen9b|gemma12b) ;;
        *) usage >&2; exit 2 ;;
    esac
done

cd "$(dirname -- "$0")"
mkdir -p models
cd models

verify() {
    printf '%s  %s\n' "$digest" "$1" | sha256sum --check --quiet
}

download() {
    repo=$1 revision=$2 file=$3 digest=$4
    if [ -f "$file" ]; then
        verify "$file" || {
            echo "Checksum mismatch. Move models/$file aside before retrying." >&2
            exit 1
        }
        echo "Already verified models/$file"
        return
    fi

    part=$file.part
    echo "Downloading models/$file"
    curl -q --fail --location --proto '=https' --retry 3 --continue-at - \
        --output "$part" "https://huggingface.co/$repo/resolve/$revision/$file"
    verify "$part" || {
        echo "Checksum mismatch. Remove models/$part before retrying." >&2
        exit 1
    }
    mv -- "$part" "$file"
    echo "Verified models/$file"
}

for model do
    case "$model" in
        qwen35b)
            download unsloth/Qwen3.5-35B-A3B-GGUF \
                bc014a17be43adabd7066b7a86075ff935c6a4e2 \
                Qwen3.5-35B-A3B-Q4_K_M.gguf \
                3b46d1066bc91cc2d613e3bc22ce691dd77e6f0d33c9060690d24ce6de494375 ;;
        gemma26b)
            download unsloth/gemma-4-26B-A4B-it-GGUF \
                c099eb48e663fd284577b04978a94ffccb261841 \
                gemma-4-26B-A4B-it-UD-Q4_K_M.gguf \
                f2c28b3dc4776931ac6f879e11f203dec637ea0f14267a86ec8f6165f63f293f ;;
        qwen30b)
            download unsloth/Qwen3-30B-A3B-Instruct-2507-GGUF \
                eea7b2be5805a5f151f8847ede8e5f9a9284bf77 \
                Qwen3-30B-A3B-Instruct-2507-Q4_K_M.gguf \
                6c997b8af17debdfb01d890214400ccbab00db6acc0ba8da5de1cc906c4774d0 ;;
        qwen27b)
            download unsloth/Qwen3.5-27B-GGUF \
                3221f178a6b842d04f1fb42f1c413534adcc0a6a \
                Qwen3.5-27B-Q4_K_M.gguf \
                84b5f7f112156d63836a01a69dc3f11a6ba63b10a23b8ca7a7efaf52d5a2d806 ;;
        gemma31b)
            download unsloth/gemma-4-31B-it-GGUF \
                c1ac76e99d5513b141e8adde7288b85c3f9c32ec \
                gemma-4-31B-it-Q4_K_M.gguf \
                38bd64c852c4b460434cc7162fa9bdcf242faf86502581a754cb72956bb17f84 ;;
        qwen4b)
            download bartowski/Qwen_Qwen3-4B-Instruct-2507-GGUF \
                ae44f08e1392f39c0e474af10c3ff8355c8b6688 \
                Qwen_Qwen3-4B-Instruct-2507-Q4_K_M.gguf \
                2fde00ce69dd4899c70d020845e2638353015bba0fdf161b3eb965f2bca4464e ;;
        qwen9b)
            download unsloth/Qwen3.5-9B-GGUF \
                3885219b6810b007914f3a7950a8d1b469d598a5 \
                Qwen3.5-9B-Q4_K_M.gguf \
                03b74727a860a56338e042c4420bb3f04b2fec5734175f4cb9fa853daf52b7e8 ;;
        gemma12b)
            download unsloth/gemma-3-12b-it-GGUF \
                d15e4c7dc21dc55d56bf8549db57a71ad8a2a35d \
                gemma-3-12b-it-Q4_K_M.gguf \
                15b8fd9d8672cd4240c178c217ca781409291f34e353d2e913b29c7602ceb3ff ;;
    esac
done
