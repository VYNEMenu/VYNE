#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Installs or updates VYNE on Linux, for PengVIn or cnf. Windows players use INSTALL-VYNE.cmd instead.
#
#   bash LINUX-ONLY.sh                     install or update
#   bash LINUX-ONLY.sh /path/to/mods       the same, into this PengVIn mods folder
#   bash LINUX-ONLY.sh /path/to/cnf        the same, for cnf (the folder with launch.sh in it)
#   bash LINUX-ONLY.sh --uninstall         remove VYNE, keep its settings
#   bash LINUX-ONLY.sh --build             PengVIn: build it here instead of using the ready-made one
#
# What goes where, inside PengVIn's mods folder:
#   vyne/                  the mod
#   .pengvin/state.toml    one line that switches VYNE on
# Other mods, and VYNE's settings in .pengvin/data/vyne/, are left alone.
#
# What goes where, inside cnf's folder (cnf runs the Windows files through Proton):
#   bin/XINPUT1_4.dll      starts VYNE with the game
#   bin/vyne/VYNE/         the menu and its settings
#   launch-vyne.sh         starts the game with VYNE; launch.sh stays as it is and starts it without
set -euo pipefail

site=https://git.gtahub.st/Anh/VYNE
origin=https://git.gtahub.st/anh/vyne/src/main/pengvin/vyne  # so PengVIn's launcher knows it and can update it
work=

stop() { printf '\n%s\n' "$1" >&2; exit 1; }
say() { printf '\n==> %s\n' "$1"; }
clean() { [[ -z $work ]] || rm -rf -- "$work"; }
trap clean EXIT

# Asks on the terminal, also when the script itself comes through a pipe.
ask() {
  local reply=
  if [[ -t 0 ]]; then read -r -p "$1" reply || true
  elif { : </dev/tty; } 2>/dev/null; then read -r -p "$1" reply </dev/tty || true
  fi
  printf '%s' "$reply"
}

yes() { [[ $(ask "$1 [y/N] ") == [yY]* ]]; }

full() {
  local p=$1
  p=${p#file://}; p=${p#[\"\']}; p=${p%[\"\']}
  [[ $p != "~" && $p != "~/"* ]] || p=$HOME${p:1}
  [[ $p == /* ]] || p=$PWD/$p
  printf '%s' "${p%/}"
}

# The mods folders PengVIn's settings name, then its own.
folders() {
  local config=${XDG_CONFIG_HOME:-$HOME/.config}/PengVIn/config.toml line
  {
    if [[ -r $config ]]; then
      sed -nE '
        /^[[:space:]]*\[/ { h; }
        /^[[:space:]]*title\.mods[[:space:]]*=/ { s/^[^=]*=[[:space:]]*["'\'']([^"'\'']*)["'\''].*/\1/p; }
        /^[[:space:]]*mods[[:space:]]*=/ { x; /title\][[:space:]]*(#.*)?$/ { x; s/^[^=]*=[[:space:]]*["'\'']([^"'\'']*)["'\''].*/\1/p; x; }; x; }
      ' "$config" | while IFS= read -r line; do [[ -z $line ]] || printf '%s\n' "$(full "$line")"; done
    fi
    printf '%s\n' "${XDG_DATA_HOME:-$HOME/.local/share}/PengVIn/mods"
  } | awk '!seen[$0]++'
}

# cnf's folder (the one with launch.sh and bin/cnf.exe) for a path in or around it.
cnf_of() {
  local d
  for d in "$1" "$1"/*/ "${1%/*}"; do
    d=${d%/}
    if [[ -n $d && -f $d/bin/cnf.exe && -f $d/launch.sh ]]; then printf '%s' "$d"; return 0; fi
  done
  return 1
}

cnf_folders() {
  local top hit here=$PWD
  [[ ! -f ${BASH_SOURCE[0]:-} ]] || here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
  {
    for top in "$here" "$HOME" /mnt/* "/run/media/${USER:-$(id -un)}"/*; do
      [[ -d $top ]] || continue
      timeout 6 find "$top" -maxdepth 5 \( -name .cache -o -name .local -o -name node_modules -o -name proc \) -prune -o -path '*/bin/cnf.exe' -type f -print 2>/dev/null &
    done
    wait
  } | while IFS= read -r hit; do
    hit=${hit%/bin/cnf.exe}
    [[ ! -f $hit/launch.sh ]] || printf '%s\n' "$hit"
  done | awk '!seen[$0]++'
}

choose() {
  local list=() cnf=() i reply
  mapfile -t cnf < <(cnf_folders)
  mapfile -t list < <(folders)
  # Without PengVIn on this computer, cnf comes first.
  if [[ ${#cnf[@]} -gt 0 && ! -d ${list[0]} ]]; then list=("${cnf[@]}" "${list[@]}"); else list+=("${cnf[@]}"); fi
  printf '\nFound:\n' >&2
  for i in "${!list[@]}"; do
    if cnf_of "${list[i]}" >/dev/null; then printf '  %d) cnf      %s\n' $((i + 1)) "${list[i]}" >&2
    else printf '  %d) PengVIn  %s%s\n' $((i + 1)) "${list[i]}" "$([[ -d ${list[i]} ]] || echo '  (not made yet)')" >&2
    fi
  done
  reply=$(ask "Press Enter for 1, type a number, or paste another PengVIn mods folder or cnf folder: ")
  [[ -n $reply ]] || reply=1
  if [[ $reply =~ ^[0-9]+$ ]]; then
    ((reply >= 1 && reply <= ${#list[@]})) || stop "There is no number $reply in the list."
    printf '%s' "${list[reply - 1]}"
  else
    reply=$(full "$reply")
    [[ -d $reply ]] || stop "There is no folder $reply"
    printf '%s' "$reply"
  fi
}

# Whether vyne/ in the mods folder is VYNE, and may be replaced or removed.
ours() {
  [[ ! -L $1 ]] || stop "$1 is a link to another folder. Remove it first."
  [[ -d $1 && -f $1/mod.toml ]] && grep -q '^library = "libvyne.so"' "$1/mod.toml" ||
    stop "$1 is not VYNE, so it is left alone. Rename it first."
}

tools() {
  PATH=$PATH:$HOME/.cargo/bin
  local id like cmd=
  if ! command -v "${CXX:-c++}" >/dev/null; then
    id=$(. /etc/os-release 2>/dev/null && echo "${ID:-}") || true
    like=$(. /etc/os-release 2>/dev/null && echo " ${ID:-} ${ID_LIKE:-} ") || true
    [[ $id != steamos && ! -e /run/ostree-booted ]] ||
      stop "VYNE has to be built, and this system cannot install a compiler. Run this script inside PengVIn's box: distrobox enter pengvin -- bash LINUX-ONLY.sh"
    case $like in
      *" fedora "* | *" rhel "*) cmd="sudo dnf install gcc-c++" ;;
      *" debian "* | *" ubuntu "*) cmd="sudo apt install g++" ;;
      *" arch "*) cmd="sudo pacman -S --needed gcc" ;;
      *suse*) cmd="sudo zypper install gcc-c++" ;;
      *) stop "VYNE needs a C++ compiler. Install GCC's g++ with your package manager, then run this again." ;;
    esac
    printf '\nVYNE is built on your computer and needs a C++ compiler:\n  %s\n' "$cmd"
    yes "Run that now?" || stop "Run it yourself, then start this script again."
    if [[ -t 0 ]]; then $cmd; else $cmd </dev/tty; fi
  fi
  if ! command -v cargo >/dev/null; then
    printf '\nVYNE needs Rust, from https://rustup.rs (it goes in your home folder).\n'
    yes "Install Rust now?" || stop "Install Rust yourself, then start this script again."
    curl --proto '=https' --tlsv1.2 -sSf https://sh.rustup.rs | sh -s -- -y --profile minimal
    command -v cargo >/dev/null || stop "Rust is installed, but cargo was not found. Open a new terminal and run this again."
  fi
}

# Whether this system's own libraries are new enough for the ready-made library.
loads() {
  local out
  out=$(LC_ALL=C ldd "$1" 2>&1) || return 1
  [[ $out != *"not found"* ]]
}

# The newest release's ready-made mod, in $work/release/pengvin/vyne.
get_release() {
  local url
  command -v curl >/dev/null || stop "This script needs curl to download VYNE. Or unzip VYNE-Release.zip and run the script in it."
  say "Downloading VYNE"
  url=$(curl --proto '=https' -fsSL --retry 2 https://git.gtahub.st/api/v1/repos/Anh/VYNE/releases/latest |
    grep -oE 'https://git\.gtahub\.st/[^"]*/VYNE-Release\.zip' | head -n 1) || return 1
  curl --proto '=https' -fL --retry 2 -o "$work/release.zip" "$url" || return 1
  mkdir -- "$work/unzipped"
  if command -v unzip >/dev/null; then unzip -q "$work/release.zip" -d "$work/unzipped"
  elif command -v bsdtar >/dev/null; then bsdtar -xf "$work/release.zip" -C "$work/unzipped"
  elif command -v python3 >/dev/null; then python3 -I -m zipfile -e "$work/release.zip" "$work/unzipped"
  else return 1
  fi || return 1
  mv -- "$work/unzipped/VYNE-Release" "$work/release" && [[ -f $work/release/pengvin/vyne/libvyne.so ]]
}

get_source() {
  say "Downloading VYNE's source"
  mkdir -- "$work/source"
  curl --proto '=https' -fL --retry 2 -o "$work/vyne.tar.gz" "$site/archive/main.tar.gz" || stop "The download failed. Try again later."
  tar -xzf "$work/vyne.tar.gz" -C "$work/source" --strip-components=1
}

# Switches VYNE on, as the launcher does.
switch_on() {
  local dir=$1/.pengvin file=$1/.pengvin/state.toml new
  mkdir -p -- "$dir"
  if [[ -s $file ]] && ! grep -qE '^\[enabled\][[:space:]]*$' "$file"; then return 1; fi
  new=$(mktemp "$dir/.state.XXXXXX")
  if [[ -s $file ]]; then
    awk '
      /^\[/ { here = 0 }
      here && /^[[:space:]]*"?vyne"?[[:space:]]*=/ { next }
      { print }
      /^\[enabled\][[:space:]]*$/ { here = 1; print "vyne = true" }
    ' "$file" >"$new"
    chmod --reference="$file" "$new"
  else
    printf '[enabled]\nvyne = true\n' >"$new"
    chmod 644 "$new"
  fi
  mv -f -- "$new" "$file"
}

same() { [[ -f $1 && -f $2 ]] && cmp -s -- "$1" "$2"; }

cnf_open() {
  local p
  for p in /proc/[0-9]*/cmdline; do
    { tr '\0' ' ' <"$p" | grep -qE '(^|[\\/ ])cnf\.exe( |$)'; } 2>/dev/null && return 0
  done
  return 1
}

# cnf: the Windows files of the release, in cnf's bin folder.
cnf_install() {
  local dir=$1 bin=$1/bin here=$2 source= mark=$1/bin/vyne/VYNE/.installed-linux file backup
  ! cnf_open || stop "Close the game first, then run this again."
  [[ ! -e $bin/vyne/vyne-loader.txt ]] || stop "VYNE already runs here through bin/vyne/vyne-loader.txt, so nothing was changed."
  [[ ! -e $bin/vise_core.dll ]] || stop "VISE is in this cnf and uses the same file (xinput1_4.dll), so nothing was changed. Take VISE out first, then run this again."
  if [[ -n $here && -f $here/cnf/XINPUT1_4.dll && -f $here/plugins/VYNE/shvi_core.dll ]]; then
    source=$here
  else
    get_release || stop "The download failed. Unzip VYNE-Release.zip and run the script in it."
    source=$work/release
    [[ -f $source/cnf/XINPUT1_4.dll ]] || stop "The newest release has no files for cnf."
  fi
  say "Installing"
  [[ -w $bin ]] || stop "Could not write to $bin. Nothing was changed."
  # Another mod's file of that name is kept; an older one of ours is not worth keeping.
  for file in "$bin"/[Xx][Ii][Nn][Pp][Uu][Tt]1_4.[Dd][Ll][Ll]; do
    [[ -e $file ]] || continue
    if ! same "$file" "$source/cnf/XINPUT1_4.dll" && ! { [[ -f $mark ]] && [[ $(sha256sum <"$file") == "$(head -n 1 "$mark")" ]]; }; then
      backup=$bin/VYNE-backup/$(date +%Y%m%d-%H%M%S)
      mkdir -p -- "$backup"
      cp -p -- "$file" "$backup/"
      printf 'Your old %s is kept in %s\n' "${file##*/}" "$backup"
    fi
    rm -f -- "$file"
  done
  mkdir -p -- "$bin/vyne/VYNE"
  cp -R -- "$source/plugins/VYNE/." "$bin/vyne/VYNE/"
  cp -- "$source/cnf/XINPUT1_4.dll" "$bin/XINPUT1_4.dll"
  {
    sha256sum <"$bin/XINPUT1_4.dll"
    (cd -- "$source/plugins/VYNE" && find . -type f)
  } >"$mark"
  cat >"$dir/launch-vyne.sh" <<'SH'
#!/usr/bin/env bash
# Starts the game with VYNE. Made by VYNE's installer. launch.sh starts it without.
export WINEDLLOVERRIDES="xinput1_4=n,b${WINEDLLOVERRIDES:+;$WINEDLLOVERRIDES}"
exec bash "$(dirname "$(realpath "$0")")/launch.sh" "$@"
SH
  chmod 755 "$dir/launch-vyne.sh"
  printf '\nVYNE is in %s\n' "$bin/vyne/VYNE"
  printf 'Start the game with:\n  %q\nLoad story mode and press F4 (controller: RB + d-pad up).\n' "$dir/launch-vyne.sh"
  [[ ! -d $bin/keyboard-mouse ]] || printf 'The keyboard and mouse patch is here too. It keeps working.\n'
  printf 'A new cnf build comes in a new folder: run this script again for that one.\n'
  printf 'If the menu does not open, look at %s and %s\n' "$bin/vyne/vyne-loader.log" "$bin/vyne/VYNE/shvi.log"
}

cnf_remove() {
  local dir=$1 bin=$1/bin mark=$1/bin/vyne/VYNE/.installed-linux file
  ! cnf_open || stop "Close the game first, then run this again."
  [[ -f $mark ]] || stop "VYNE was not installed here by this script."
  if [[ -f $bin/XINPUT1_4.dll && $(sha256sum <"$bin/XINPUT1_4.dll") == "$(head -n 1 "$mark")" ]]; then rm -f -- "$bin/XINPUT1_4.dll"
  else printf 'Kept, it was changed: %s\n' "$bin/XINPUT1_4.dll"
  fi
  tail -n +2 "$mark" | while IFS= read -r file; do
    [[ $file == ./* && $file != *..* ]] || continue
    rm -f -- "$bin/vyne/VYNE/$file"
  done
  rm -f -- "$mark" "$bin/vyne/vyne-loader.log" "$dir/launch-vyne.sh"
  find "$bin/vyne" -depth -type d -empty -delete
  # What was there before VYNE, for example the keyboard and mouse patch.
  if [[ -d $bin/VYNE-backup && ! -e $bin/XINPUT1_4.dll ]]; then
    file=$(find "$bin/VYNE-backup" -iname xinput1_4.dll -type f | LC_ALL=C sort | tail -n 1)
    if [[ -n $file ]]; then cp -p -- "$file" "$bin/XINPUT1_4.dll"; printf 'The XINPUT1_4.dll that was there before VYNE is back.\n'; fi
  fi
  printf '\nRemoved VYNE from %s\n' "$dir"
  [[ ! -d $bin/vyne ]] || printf 'Your settings are still in %s\n' "$bin/vyne/VYNE"
}

main() {
  local uninstall= build= mods= cnf= arg here= source= version library dest staging name
  for arg in "$@"; do
    case $arg in
      --uninstall) uninstall=1 ;;
      --build) build=1 ;;
      -h | --help) printf 'bash LINUX-ONLY.sh [--uninstall | --build] [PengVIn mods folder or cnf folder]\n'; return ;;
      -*) stop "Unknown option $arg" ;;
      *) mods=$(full "$arg"); [[ -d $mods ]] || stop "There is no folder $mods" ;;
    esac
  done
  [[ $(uname -s) == Linux ]] || stop "This script is only for Linux. On Windows, use INSTALL-VYNE.cmd."
  [[ $(uname -m) == x86_64 ]] || stop "VYNE only runs on 64-bit x86 computers."
  [[ $EUID != 0 || -n ${VYNE_ALLOW_ROOT:-} ]] || stop "Run this as yourself, without sudo."

  printf 'VYNE for Linux (PengVIn and cnf)\n'
  [[ -n $mods ]] || mods=$(choose)
  if cnf=$(cnf_of "$mods"); then
    [[ -z $build ]] || stop "--build is only for PengVIn."
    if [[ -n $uninstall ]]; then cnf_remove "$cnf"; return; fi
    work=${XDG_CACHE_HOME:-$HOME/.cache}
    mkdir -p -- "$work"
    work=$(mktemp -d "$work/vyne-install.XXXXXX")
    [[ ! -f ${BASH_SOURCE[0]:-} ]] || here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
    cnf_install "$cnf" "$here"
    return
  fi
  dest=$mods/vyne
  if [[ -n $uninstall ]]; then
    [[ -e $dest || -L $dest ]] || stop "VYNE is not in $mods"
    ours "$dest"
    rm -rf -- "$dest"
    printf '\nRemoved %s\nYour settings are still in %s\n' "$dest" "$mods/.pengvin/data/vyne"
    return
  fi
  if [[ -e $dest || -L $dest ]]; then
    ours "$dest"
    if [[ -f $dest/.pengvin-browser.json ]] && ! grep -qF "\"$origin\"" "$dest/.pengvin-browser.json"; then
      stop "This VYNE came from another source in PengVIn's launcher. Remove it there first; your settings stay."
    fi
  fi
  work=${XDG_CACHE_HOME:-$HOME/.cache}
  mkdir -p -- "$work"
  work=$(mktemp -d "$work/vyne-install.XXXXXX")
  [[ ! -f ${BASH_SOURCE[0]:-} ]] || here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
  # Ready-made in the unzipped release, else in a copy of the repository, else the newest release.
  if [[ -z $build && -n $here && -f $here/pengvin/vyne/libvyne.so ]]; then
    source=$here/pengvin/vyne
  elif [[ -n $here && -f $here/pengvin/vyne/build.rs && -d $here/samples/trainer ]]; then
    build=1 source=$here/pengvin/vyne
  elif [[ -z $build ]] && get_release; then
    source=$work/release/pengvin/vyne
  else
    build=1
  fi
  if [[ -z $build ]] && ! loads "$source/libvyne.so"; then
    printf '\nThe ready-made VYNE needs a newer Linux than this one, so it is built here instead.\n'
    build=1 source=
  fi
  if [[ -n $build ]]; then
    tools
    [[ -n $source ]] || { get_source; source=$work/source/pengvin/vyne; }
  fi
  version=$(sed -nE 's/^version = "([^"]*)".*/\1/p' "$source/mod.toml")
  library=$source/libvyne.so
  if [[ -n $build ]]; then
    say "Building VYNE $version (a few minutes, about 3 GB of memory)"
    (cd -- "$source" && cargo build --profile quick --locked --target-dir "$work/target") ||
      stop "The build failed. Nothing was changed. The lines above say why; add them to your bug report."
    library=$work/target/quick/libvyne.so
    [[ -f $library ]] || stop "The build made no libvyne.so. Nothing was changed."
  fi

  say "Installing"
  mkdir -p -- "$mods"
  staging=$mods/.vyne.staging
  rm -rf -- "$staging"
  mkdir -- "$staging"
  for name in mod.toml icon.svg README.md LICENSE THIRD-PARTY.txt; do cp -- "$source/$name" "$staging/"; done
  cp -- "$library" "$staging/libvyne.so"
  cat >"$staging/.pengvin-browser.json" <<JSON
{
  "id": "vyne",
  "version": "$version",
  "commit": "",
  "source_tree": "",
  "source": "gtahub",
  "requires": [],
  "method": "source",
  "prebuilt_sha256": "",
  "origin": "$origin"
}
JSON
  if [[ -e $dest ]]; then
    mv -- "$dest" "$work/old"
  fi
  if ! mv -- "$staging" "$dest"; then
    [[ ! -e $work/old ]] || mv -- "$work/old" "$dest"
    stop "Could not write to $mods. Nothing was changed."
  fi

  printf '\nVYNE %s is in %s\n' "$version" "$dest"
  if switch_on "$mods"; then
    printf 'It is switched on. '
  else
    printf 'Switch VYNE on in the launcher: Mods, then Installed. '
  fi
  printf 'If the game or the launcher is open, restart it.\nLoad story mode and press F4 (controller: RB + d-pad up).\n'
  printf 'To update, run the LINUX-ONLY.sh of the newest release. Log: %s\n' "$mods/.pengvin/logs/vyne.log"
}

main "$@"
