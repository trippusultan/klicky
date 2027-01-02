#!/usr/bin/env bash
# Design fixture only. Real child processes, simulated manager replies and input.
set -euo pipefail
umask 077
root=$(mktemp -d /tmp/klicky-413.XXXXXXXX)
trap 'rm -rf -- "$root"' EXIT
count=0
check() {
    if [[ $1 != "$2" ]]; then
        printf 'FAIL %s: expected <%s>, got <%s>\n' "$scenario" "$2" "$1" >&2
        exit 1
    fi
}
pass() {
    printf 'ok %s\n' "$scenario"
    count=$((count + 1))
}

# Exercise the checkout's updater with the same isolation as tests/unix_update.rs.
# The script runs in a child shell with no external executables on PATH.
updater=$(cat "$(dirname "$0")/../../src/update/unix.sh")
baseline() {
    scenario="current updater / $1"
    local status=0
    PATH=/dev/null failure=$4 /bin/sh -c '
        id() { echo 1000; }
        launcher() {
            echo "$*"
            test "$*" != "$failure"
        }
        sudo() {
            case "$failure" in
                package) return 42 ;;
                signal) kill -TERM "$$" ;;
            esac
        }
    '"$updater" fixture apt launcher "$2" "$3" >"$root/trace" 2>"$root/error" || status=$?
    check "$status" "$5"
    check "$(<"$root/trace")" $'service stop\nstop'"$6"
    [[ $(<"$root/error") == *"${7:-}"* ]] || exit 1
    pass
}
paused=$'\nservice start\npause'
baseline stopped 0 0 none 0 ''
baseline running 1 0 none 0 $'\nservice start'
baseline paused 1 1 none 0 "$paused"
baseline package-failure 1 1 package 42 "$paused"
baseline cancellation 1 1 signal 143 "$paused"
baseline restart-failure 1 1 'service start' 1 $'\nservice start' 'did not restart'
baseline pause-failure 1 1 pause 1 "$paused" 'could not restore Pause'

# Proposed contract. Fixed labels model the identities supplied by a manager.
identity="$UID klicky request1 generation1 child1"
begin() {
    scenario="proposal / $1"
    dir=$root/$1
    mkdir "$dir"
    printf '%s\n' "$identity" >"$dir/identity"
    echo pending >"$dir/state"
    : >"$dir/events"
    : >"$dir/dispatch"
    echo compatible >"$dir/protocol"
    echo unpaused >"$dir/playback"
}
usable() {
    [[ -d $dir && -O $dir && $(stat -c %a "$dir") == 700 &&
       -r $dir/protocol && $(<"$dir/protocol") == compatible ]]
}
transition() (
    flock -x 9
    usable || return 0
    local state
    state=$(<"$dir/state")
    case "$state/$1" in
        pending/start) echo start >>"$dir/dispatch"; echo starting ;;
        starting/confirmed) echo authorized ;;
        starting/unknown|pending/unknown|authorized/unknown|authorized/cancel|\
        authorized/exit|authorized/reload|claimed/reload|claimed/exit|\
        claimed/unknown|claimed/cancel) echo fenced ;;
        fenced/stopped-idle) echo retired ;;
        *) return 0 ;;
    esac >"$dir/next"
    mv "$dir/next" "$dir/state"
) 9>"$root/lock"
key() {
    case $(<"$dir/state") in
        running|claimed)
            if [[ $(<"$dir/playback") == paused ]]; then
                echo key-blocked
            else
                echo key-played
            fi >>"$dir/events" ;;
    esac
}
admit() (
    flock -x 9
    usable || return 0
    local state
    state=$(<"$dir/state")
    if [[ $state == retired && $1 == manual ]]; then
        echo unpaused >"$dir/playback"
        echo normal >>"$dir/events"
        echo running >"$dir/state"
        key
    elif [[ $state == authorized && -n $1 && $1 == "$(<"$dir/identity")" ]]; then
        echo paused >"$dir/playback"
        echo claimed >"$dir/state"
        # A key before confirmation must encounter Pause already set.
        key
        echo "ack $1" >>"$dir/events"
    fi
) 9>"$root/lock"

authorize() { transition start; transition confirmed; }
expected=$'key-blocked\nack '"$identity"
gate() {
    mkfifo "$dir/release" "$dir/ready"
    exec 3<>"$dir/release" 4<>"$dir/ready"
}
launch() {
    (
        echo waiting >&4
        read -r -N 1 -t 10 <&3
        admit "$1"
    ) &
    child=$!
    read -r -t 10 <&4
}
release() { echo go >&3; wait "$1"; }

begin matching-once
authorize
admit "$identity"
admit "$identity"
check "$(<"$dir/events")" "$expected"
pass

begin competing-claims
authorize
gate
launch "$identity"; first=$child
launch "$identity"; second=$child
printf 'ab' >&3
wait "$first"
wait "$second"
check "$(<"$dir/events")" "$expected"
pass

for field in owner service request generation child; do
    begin "wrong-$field"
    authorize
    read -r owner service request generation child <<<"$identity"
    printf -v "$field" '%s' other
    admit "$owner $service $request $generation $child"
    check "$(<"$dir/events")" ''
    check "$(<"$dir/state")" authorized
    pass
done

begin delayed-confirmation
transition start
gate
launch "$identity"
key
check "$(<"$dir/events")" ''
transition confirmed
release "$child"
check "$(<"$dir/events")" "$expected"
pass

for phase in stop start cancel; do
    begin "fence-$phase"
    gate
    launch "$identity"
    case $phase in
        stop) transition unknown; trace='' ;;
        start) transition start; transition unknown; trace=start ;;
        cancel) authorize; transition cancel; trace=start ;;
    esac
    transition start
    transition confirmed
    transition stopped-with-job
    admit "$identity"
    admit manual
    key
    check "$(<"$dir/events")" ''
    check "$(<"$dir/state")" fenced
    check "$(<"$dir/dispatch")" "$trace"
    transition stopped-idle
    release "$child"
    check "$(<"$dir/events")" ''
    admit manual
    check "$(<"$dir/events")" $'normal\nkey-played'
    pass
done

# Exercise both lock orders at admission. The child may have committed even
# when its acknowledgement never reached the updater.
original=$identity
identity="$UID klicky request1 generation1 pid42 child1"
expected=$'key-blocked\nack '"$identity"
for scenario_name in lost-reply reused-pid manager-reload manager-crash daemon-exit cancel-first claim-first; do
    begin "$scenario_name"
    authorize
    gate
    launch "$identity"
    waiting=$child
    case $scenario_name in
        reused-pid)
            # Same manager generation and numeric PID, different birth nonce.
            admit "${identity% *} replacement"
            check "$(<"$dir/events")" ''
            transition exit ;;
        manager-reload) transition reload ;;
        cancel-first) transition cancel ;;
        *)
            release "$waiting"
            check "$(<"$dir/events")" "$expected"
            case $scenario_name in
                lost-reply) transition unknown ;;
                manager-crash) transition reload ;;
                daemon-exit) transition exit ;;
                claim-first) transition cancel ;;
            esac ;;
    esac
    case $scenario_name in
        reused-pid|manager-reload|cancel-first) release "$waiting"; before='' ;;
        *) before=$expected ;;
    esac
    transition start
    transition confirmed
    transition stopped-with-job
    admit "$identity"
    admit manual
    check "$(<"$dir/dispatch")" start
    check "$(<"$dir/events")" "$before"
    check "$(<"$dir/state")" fenced
    transition stopped-idle
    admit "$identity"
    admit manual
    check "$(<"$dir/events")" "${before:+$before$'\n'}"$'normal\nkey-played'
    pass
done

identity=$original
begin missing-identity
authorize
admit ''
check "$(<"$dir/events")" ''
pass

begin unsafe-runtime
authorize
chmod 755 "$dir"
admit "$identity"
check "$(<"$dir/events")" ''
pass

begin missing-runtime
saved=$dir
dir=$root/absent
transition start
admit "$identity"
[[ ! -e $dir ]]
check "$(<"$saved/dispatch")" ''
pass

begin old-binary
echo incompatible >"$dir/protocol"
authorize
admit "$identity"
check "$(<"$dir/dispatch")" ''
check "$(<"$dir/events")" ''
pass
printf '%s checks passed\n' "$count"
