# Klicky adapter review evidence

The screenshots and desktop logs below come from Waybar 0.9.24 and i3blocks 1.4 running in separate Sway 1.9 sessions on headless Wayland. The bar sessions used a scripted CLI and virtual pointer input. Local paths in the logs and configs were normalized before publication.

## Waybar #238

Tested commit [409b09b](https://github.com/Muneer320/klicky/commit/409b09babc12c0892456801c36f75defb3c674ee).

- [Results](waybar/results.txt), [CLI calls](waybar/cli-calls.log), [Waybar config](waybar/config.jsonc), [CSS](waybar/style.css), [Sway config](waybar/sway.conf)
- Delayed click: [before](waybar/09-delay-before.png), [during](waybar/10-delay-during.png), [after](waybar/11-delay-after.png). The bar showed pause after 2.43 seconds with a ten-second poll interval. The second module displayed 14 before and after the refresh. It listens on signal 9 while Klicky uses signal 8.
- [Literal markup in the pack name](waybar/02-escaped-tooltip.png), [error](waybar/16-unresponsive-cli.png), [recovery](waybar/17-recovered.png)

## i3blocks #240

Tested commit [f7380c6](https://github.com/Muneer320/klicky/commit/f7380c64dced0267e7b860e230d5763d0eec38d7).

- [Results](i3blocks/results.txt), [CLI calls](i3blocks/cli-calls.log), [i3blocks config](i3blocks/i3blocks.conf), [Sway config](i3blocks/sway.conf)
- [Pause](i3blocks/03-pause-click.png), [resume](i3blocks/05-resume-click.png), [lower limit](i3blocks/08-lower-limit.png), [error](i3blocks/16-unresponsive-cli.png), [recovery](i3blocks/17-recovered.png)
- An immediate five-event scroll burst registered as one step. Steps sent 150 ms apart reached the cap.

## Released CLI check

Both checked-out adapters passed [pause, volume while paused, shutdown and restart against released Klicky 0.7.0](released-klicky-0.7.0.log) in a separate isolated foreground-engine test. This test used a virtual keyboard and an ALSA null sink. It did not measure audio playback.
