#!/bin/sh
# Installs the game list's probe on the dedicated server's host
# (server/docs/docker.md): the halo-probe image (the dedicated server's
# Dockerfile, with this game), probe.sh, and the probe user, whose key may
# only probe. Run from the repository:
#   server/deploy/deploy-probe.sh user@host path/to/chupathingyce-server "ssh-ed25519 AAAA... site"
# (the dedicated server program probes too: HALO_PROBE). Without the key,
# an update: the image and the scripts, the probe user's key as it was.
# The dedicated server (its image, its service) is left as it is.
set -eu
host=$1
binary=$2
key=${3:-}
here=$(dirname "$0")
# (exactly one OpenSSH public key on one line: a type, the key, and at most
# a plain comment)
newline='
'
if [ -n "$key" ]; then
	case "$key" in
	*"$newline"* | *"$(printf '\r')"*)
		echo "deploy-probe.sh: the site's key must be one line" >&2; exit 1 ;;
	esac
	printf '%s\n' "$key" | grep -Eq '^(ssh-ed25519|ssh-rsa|ecdsa-sha2-nistp(256|384|521)|sk-ssh-ed25519@openssh\.com|sk-ecdsa-sha2-nistp256@openssh\.com) [A-Za-z0-9+/]+={0,3}( [ -~]*)?$' \
		|| { echo "deploy-probe.sh: the site's key isn't one OpenSSH public key" >&2; exit 1; }
fi
# the image's platform: the server's architecture
arch=$("$here/server-arch.sh" "$binary")

ssh "$host" 'sudo mkdir -p /opt/halo-probe/image/bin/'"$arch"' && sudo chown -R "$(id -un)" /opt/halo-probe'
scp "$binary" "$host:/opt/halo-probe/image/bin/$arch/chupathingyce-server"
scp "$here/Dockerfile" "$host:/opt/halo-probe/image/"
scp "$here/probe.sh" "$here/probe-ssh.sh" "$host:/opt/halo-probe/"
ssh "$host" 'set -e
	sudo docker build -q --pull --platform linux/'"$arch"' --build-arg TARGETARCH='"$arch"' -t halo-probe /opt/halo-probe/image
	sudo chown root:root /opt/halo-probe /opt/halo-probe/probe.sh /opt/halo-probe/probe-ssh.sh
	sudo chmod 755 /opt/halo-probe/probe.sh /opt/halo-probe/probe-ssh.sh'
# (an update without the site's key keeps the probe user as it is)
if [ -z "$key" ]; then
	ssh "$host" 'id probe >/dev/null && sudo test -s ~probe/.ssh/authorized_keys' \
		|| { echo "deploy-probe.sh: no probe user yet: give the site's SSH key" >&2; exit 1; }
	exit 0
fi
# (the key's line goes through folders of this run's own, here and on the
# host, made by mktemp: no name in a shared /tmp another user could take first)
local_folder=$(mktemp -d)
trap 'rm -rf "$local_folder"' EXIT
printf 'restrict,command="/opt/halo-probe/probe-ssh.sh" %s\n' "$key" > "$local_folder/probe_authorized_keys"
remote_folder=$(ssh "$host" 'mktemp -d')
case "$remote_folder" in
"" | [!/]* | *[!A-Za-z0-9/._-]*) echo "deploy-probe.sh: no folder of its own on the host" >&2; exit 1 ;;
esac
scp "$local_folder/probe_authorized_keys" "$host:$remote_folder/probe_authorized_keys"
ssh "$host" 'set -e
	id probe >/dev/null 2>&1 || sudo useradd --system --create-home --shell /bin/sh probe
	sudo install -d -o probe -g probe -m 700 ~probe/.ssh
	sudo install -o probe -g probe -m 600 '"$remote_folder"'/probe_authorized_keys ~probe/.ssh/authorized_keys
	rm -rf '"$remote_folder"'
	echo "probe ALL=(root) NOPASSWD: /opt/halo-probe/probe.sh" | sudo tee /etc/sudoers.d/halo-probe >/dev/null
	sudo chmod 440 /etc/sudoers.d/halo-probe
	sudo visudo -cf /etc/sudoers.d/halo-probe'
