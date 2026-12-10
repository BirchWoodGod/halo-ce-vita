#!/usr/bin/env bash
# Installs the Linux jobs' Ubuntu packages (APT_PACKAGES), from APT_CACHE
# when it has them (APT_CACHE_HIT: the cache restored is this key's own),
# else downloading first: each try cut off after 5 minutes (sooner when the
# 15 minutes for all of them run out), and a try that fails starts the next
# from another Ubuntu mirror, keeping the .debs already fetched. Only then
# is anything installed, offline. LLVM_MAJOR, when set, adds apt.llvm.org's
# clang of that major version, its signing key checked against the one
# pinned here. (One Ubuntu mirror that stalls has cost runs their toolchain.)
# apt.llvm.org's signing key (6084F3CF814B57C1CF12EFD515CF4D18AF4F7421) as
# it was when pinned: a changed key stops the run
LLVM_KEY_SHA256=8b2a587ffd672c4687e7581dad4b2f6c1bb2ad6b480cd9771ba2ff48e0b8c75d
set -euo pipefail
cache=${APT_CACHE:?}
read -r -d '' -a packages <<< "${APT_PACKAGES:?}" || true
mkdir -p "$cache/debs/partial" "$cache/lists/partial"
sudo chown _apt "$cache/debs/partial" "$cache/lists/partial" 2> /dev/null || true
printf '%s\n' 'Acquire::Retries "2";' 'Acquire::http::Timeout "20";' 'Acquire::https::Timeout "20";' \
  'Acquire::Languages "none";' "Dir::Cache::archives \"$cache/debs/\";" "Dir::State::lists \"$cache/lists/\";" \
  | sudo tee /etc/apt/apt.conf.d/80-ci > /dev/null
if [ -n "${LLVM_MAJOR:-}" ]; then
  [ -s "$cache/apt.llvm.org.asc" ] \
    || curl -fsSL --retry 3 --max-time 60 -o "$cache/apt.llvm.org.asc" https://apt.llvm.org/llvm-snapshot.gpg.key
  echo "${LLVM_KEY_SHA256:?}  $cache/apt.llvm.org.asc" | sha256sum -c -
  sudo install -d -m 0755 /etc/apt/keyrings
  sudo install -m 0644 "$cache/apt.llvm.org.asc" /etc/apt/keyrings/apt.llvm.org.asc
  echo "deb [signed-by=/etc/apt/keyrings/apt.llvm.org.asc] http://apt.llvm.org/noble/ llvm-toolchain-noble-$LLVM_MAJOR main" \
    | sudo tee /etc/apt/sources.list.d/llvm.list > /dev/null
fi
apt_install() { sudo DEBIAN_FRONTEND=noninteractive apt-get install -y -q --no-install-recommends "$@" "${packages[@]}"; }
keep() { sudo rm -rf "$cache/debs/partial" "$cache/lists/partial" "$cache/debs/lock" "$cache/lists/lock"; sudo chown -R "$(id -u):$(id -g)" "$cache"; }
if [ "${APT_CACHE_HIT:-}" = true ] && compgen -G "$cache/lists/*Packages*" > /dev/null; then
  if apt_install --no-download; then echo "apt: installed from the cache"; keep; exit 0; fi
  echo "::notice::apt: the cache lacks some of the packages; downloading them"
fi
# (the runner's mirror list, then two more; each try puts the next first)
mirrors=${APT_MIRRORS:-/etc/apt/apt-mirrors.txt}
list=()
if [ -f "$mirrors" ]; then
  while read -r uri _; do case "$uri" in "" | "#"*) ;; *) list+=("$uri") ;; esac; done < "$mirrors"
  for uri in http://archive.ubuntu.com/ubuntu/ http://azure.archive.ubuntu.com/ubuntu/; do
    case " ${list[*]:-} " in *" $uri "*) ;; *) list+=("$uri") ;; esac
  done
fi
# (a slow mirror that is still sending gets up to 300 s a try; one that
# stops sending fails sooner on Acquire::http::Timeout, which is also
# apt's data timeout)
updated=0 downloaded=0 deadline=$((SECONDS + ${APT_DOWNLOAD_SECONDS:-900}))
for try in 1 2 3 4; do
  if [ "$try" -gt 1 ] && [ "${#list[@]}" -gt 1 ]; then
    for ((i = 0; i < ${#list[@]}; i++)); do
      printf '%s\tpriority:%d\n' "${list[(i + try - 1) % ${#list[@]}]}" $((i + 1))
    done | sudo tee "$mirrors" > /dev/null
    echo "apt: try $try, from ${list[(try - 1) % ${#list[@]}]} first"
  fi
  if [ "$updated" = 0 ]; then sudo timeout 120 apt-get update -q && updated=1; fi
  left=$((deadline - SECONDS))
  [ "$left" -gt 0 ] || { echo "apt: out of time for downloads" >&2; break; }
  if [ "$updated" = 1 ] && sudo timeout $((left < 300 ? left : 300)) \
    apt-get install -y -q --no-install-recommends --download-only "${packages[@]}"; then
    downloaded=1; break
  fi
  echo "apt: try $try of 4 failed" >&2
  sleep 5
done
[ "$downloaded" = 1 ] || { echo "::error::apt: could not download the packages"; exit 1; }
sudo apt-get autoclean -q
apt_install --no-download
keep
