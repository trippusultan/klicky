# Pause during Unix update recovery

This is a standalone WSL2 experiment for [Klicky #413](https://github.com/Muneer320/klicky/issues/413).
Run it from the root of this checkout with Bash 5, flock and GNU coreutils.
Use a trusted checkout because the first seven checks execute its Unix update script.

```sh
bash -n probes/413/matrix.sh
timeout 30 bash probes/413/matrix.sh
```

The fixture creates a private directory under /tmp and removes it on exit.
It uses local child processes and FIFO gates. The timeout is a deadlock guard.
No installed service, package manager, real keyboard or audio device is required.

## What the checks mean

The first seven cases run [the current updater](../../src/update/unix.sh) in
a child shell with PATH disabled and stub commands. They check the command
order for stopped, running and paused sessions, package failure, SIGTERM,
restart failure and Pause failure. A passing paused case reproduces the gap.
The launcher still receives service start before pause.

The other 22 cases exercise a proposed contract. A simulated manager binds
the request to an owner, service, generation and child nonce. The labels are
fixed test data. A replacement child with a new nonce cannot claim the original
request. Two child processes compete under flock. Only one may claim it.
The winner must block a simulated key before acknowledging the request.

The seven additional cases model lost replies, PID reuse, manager reload
or crash, daemon exit and both lock orders for cancellation versus claim.
The model assumes a surviving fence and a reliable child birth nonce.
It cannot prove either property for an installed service. The original
results.txt records the earlier 22-check WSL2 run only.

Ambiguous stop, ambiguous start and cancellation each fence the request.
The fixture attempts a retry, a late confirmation and a manual start. It
requires zero new dispatches and zero admissions until a confirmed stop with
no pending job. After retirement it releases a delayed child, checks for zero
admissions, then checks that an independent manual start plays normally.
Missing identity, a missing runtime, unsafe permissions and an incompatible
protocol must fail closed.

## Results

On WSL2 kernel 6.6.87.2-microsoft-standard-WSL2 with Bash 5.1.8, all 22 checks
passed in 20 consecutive runs against upstream 9a6dbdf58026b644f0deea6e3ab03ea1f64b40cd.
See [one full run](results.txt). Three separate fault injections each failed
as expected. Starting unpaused and leaving a request reusable both failed
matching-once. Retiring with a pending job failed fence-stop.

This experiment does not establish native manager identity delivery, actual
input ordering, or live upgrade safety. The proposed state transitions are
fixture code only. The earlier [systemd](https://github.com/trippusultan/klicky/actions/runs/51992743552)
and [launchd](https://github.com/trippusultan/klicky/actions/runs/51998481588)
probes used dummy jobs. Production transport and ownership remain open.
