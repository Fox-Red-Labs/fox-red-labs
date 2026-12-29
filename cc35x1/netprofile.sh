# SPDX-License-Identifier: BSD-3-Clause
# Network profile for CC35X1 firmware builds. Source it from a build script:
#     . "$TOP/cc35x1/netprofile.sh"; netprofile_load "<default profile folder>"
# It sets NP_SSID, NP_PASS, NP_ALLOW (names separated by |) and NP_FROM (the file, or empty).
#
# The profile is a small local file that is never tracked (git ignores network-profile.env and *.netprofile.env):
#     WIFI_SSID=<network name>
#     WIFI_PASSWORD=<key>            (empty for an open network)
#     WIFI_ALLOW=<name>|<name>       (optional: more names the image may join; the profile's own name is always on the list)
# Pick it with NET_PROFILE=<file>, or put network-profile.env in the build script's folder.
# With no profile there is no network: NP_SSID is empty and the image built from it joins nothing.
# NET_ALLOW="a|b" adds names to the allow list without a profile (for an image that gets its network over Bluetooth).
# The older HOME_SSID and WIFI_ENV variables, and the folders the builds used to search for a password file, are not read
# any more: a build that still sets them stops, so a network cannot be picked up by accident.
netprofile_load() {
	local dir="${1:-.}" f="${NET_PROFILE:-}" line
	NP_SSID=""; NP_PASS=""; NP_ALLOW="${NET_ALLOW:-}"; NP_FROM=""
	if [ -n "${HOME_SSID:-}" ] || [ -n "${WIFI_ENV:-}" ]; then
		echo "HOME_SSID and WIFI_ENV are not read any more. Put WIFI_SSID= and WIFI_PASSWORD= in a local profile file and pass NET_PROFILE=<file> (see cc35x1/netprofile.sh)." >&2
		return 2
	fi
	[ -n "$f" ] || { [ -f "$dir/network-profile.env" ] && f="$dir/network-profile.env"; }
	if [ -z "$f" ]; then
		echo "note: no network profile (NET_PROFILE=<file>): this image will not join any network" >&2
		return 0
	fi
	[ -f "$f" ] || { echo "network profile not found: $f" >&2; return 2; }
	if git ls-files --error-unmatch -- "$f" >/dev/null 2>&1; then
		echo "refusing $f: it is tracked by git. Keep the profile outside the repository, or untracked under a name git ignores." >&2; return 2
	fi
	NP_FROM="$f"
	_np_get() { { grep -m1 "^$1=" "$f" || true; } | cut -d= -f2- | sed -e 's/^"\(.*\)"$/\1/' -e "s/^'\(.*\)'\$/\1/"; }
	NP_SSID="$(_np_get WIFI_SSID)"; NP_PASS="$(_np_get WIFI_PASSWORD)"
	line="$(_np_get WIFI_ALLOW)"; [ -z "$line" ] || NP_ALLOW="${NP_ALLOW:+$NP_ALLOW|}$line"
	[ -n "$NP_SSID" ] || { echo "$f has no WIFI_SSID=" >&2; return 2; }
	case "|$NP_ALLOW|" in *"|$NP_SSID|"*) ;; *) NP_ALLOW="${NP_ALLOW:+$NP_ALLOW|}$NP_SSID";; esac
	echo "network profile: $(basename "$f"); the image joins only the names on its allow list ($(printf '%s' "$NP_ALLOW" | awk -F'|' '{print NF}'))" >&2
	return 0
}
