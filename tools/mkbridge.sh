#!/bin/sh
# mkbridge.sh - LinCPC Bridge (bridge/, plan item 253) published for other PCs, .NET 10 inside: nothing else to install
#
#   tools/mkbridge.sh [RID ...]     win-x64 linux-x64 osx-x64 osx-arm64 (all four); others as linux-arm64 are possible, for which
#                                   the SDK fetches its runtime from nuget.org the first time
#
# build/bridge/RID has the program, dist/lincpc-bridge-VERSION-RID.tar.gz (.zip for Windows) the same packed with its README.
# The installer for Windows is made of build/bridge/win-x64: make bridge-setup.
set -eu
cd "$(dirname "$0")/.."
DOTNET=${DOTNET:-$(command -v dotnet || echo "$HOME/.dotnet/dotnet")}
export DOTNET_CLI_TELEMETRY_OPTOUT=1
VER=$(sed -n 's/.*<Version>\([0-9]*\.[0-9]*\).*/\1/p' bridge/LinCPC.Bridge/LinCPC.Bridge.csproj)
mkdir -p dist build/bridge
[ $# -gt 0 ] || set -- win-x64 linux-x64 osx-x64 osx-arm64
for rid in "$@"; do
    out=build/bridge/$rid
    rm -rf "build/bridge/${rid:?}"
    "$DOTNET" publish bridge/LinCPC.Bridge -c Release -r "$rid" --self-contained -p:PublishSingleFile=true -p:DebugType=none \
        -nodeReuse:false -p:UseSharedCompilation=false -o "$out" -v q -nologo
    name=lincpc-bridge-$VER-$rid
    python3 tools/packbridge.py "$out" bridge/README.txt dist "$name"
done
