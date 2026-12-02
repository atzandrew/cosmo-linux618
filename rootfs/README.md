# rootfs: files installed on the Cosmo's Debian root system

Paths mirror the device. Install as root with root ownership, e.g.
`tar -C rootfs -cf - <paths> | ssh <cosmo> 'sudo tar --no-same-owner -C / -xf -'`,
then `systemctl daemon-reload` for units.

- `etc/systemd/system/cosmo-boot-ok.service`, `usr/local/sbin/cosmo-boot-ok`:
  clear the initramfs tripwire (COSMO-OK in `cache`) once multi-user.target
  is reached (no SSH or network dependency).
  Enabled for multi-user.target.
- `usr/local/bin/cosmo-power` (+ `reboot`, `shutdown`, `poweroff`, `halt`
  links), `etc/sudoers.d/cosmo-power` (mode 0440): any user may reboot or
  power off without a password.
- `etc/udev/rules.d/61-cosmo-accel-mount.rules`,
  `etc/udev/rules.d/81-cosmo-accel-poll.rules`: automatic screen rotation.
  The first gives iio-sensor-proxy the BMI160 mount matrix (landscape is
  normal, as Plasma sees the panel), the second makes it poll the sensor
  (it has no trigger, so the buffered driver never starts). Set Plasma's
  Automatic rotation to Always. After iio-sensor-proxy restarts, KWin does
  not claim the sensor again until that setting is changed and set back.
- `usr/local/bin/cosmo-touchpad-tray`, `etc/xdg/autostart/cosmo-touchpad-tray.desktop`,
  `usr/local/bin/cosmo-touchpad`: tray icon and command for the cover
  display touchpad: off, on, or auto (off while held upright). Needs
  `python3-pyqt6`. The mode is kept by cosmo-codi in
  `/var/lib/cosmo-codi/touchpad`; the control pipe is group `input`.
- `usr/local/bin/cosmo-panel-rotate`, `etc/xdg/autostart/cosmo-panel-rotate.desktop`:
  held upright the screen is 540 px wide and the open windows get no room
  in the panel. While upright the task bar moves to a second row just above
  the main panel (launcher, tray, clock), and both rows are centred by
  flexible spacers; in landscape it goes back next to the launcher. Uses
  Plasma scripting and needs `python3-pyqt6`. The tray
  itself is never moved: a tray made by a script has no applets until
  plasmashell restarts. Widgets cannot be reordered from a script, but one
  added at a position lands there.
- `usr/local/sbin/cosmo-power-key`, `etc/systemd/system/cosmo-power-key.service`
  (enabled), `etc/systemd/logind.conf.d/cosmo-power-key.conf`: hold the power
  (Esc) key 4 s = clean power off; a tap is Esc; logind ignores power keys. Needs mt6358-keys on.

## Modem and calls (experimental, see `modem/README.md`)

- `usr/local/sbin/cosmo-lte`, `etc/cosmo-lte.conf`,
  `etc/systemd/system/cosmo-lte.service` (+ `.timer`),
  `usr/lib/systemd/system-sleep/cosmo-lte-sleep`: boot the modem
  (`/usr/local/lib/cosmo-lte/cosmo-md1.ko`, `/usr/local/sbin/ccci-fsd` on the
  NVRAM copy in `/var/lib/ccci-fs`) and keep it healthy; `MODE=mm` hands
  registration, data and SMS to ModemManager; `SUSPEND_MODEM=keep` keeps it
  running across sleep.
- `etc/systemd/system/ModemManager.service.d/cosmo-no-suspend-resume.conf`:
  ModemManager must not re-probe the modem after sleep.
- `usr/local/sbin/cosmo-voice`, `etc/systemd/system/cosmo-voice.service`,
  `etc/default/cosmo-voice`: call audio (speech control, routes, earpiece
  end from the accelerometer, sleep inhibitor during calls, control socket
  `/run/cosmo-voice/ctl.sock` for the loudspeaker and mute).
- `usr/lib/systemd/system-sleep/cosmo-accel-resume`: rebinds the BMI160
  after deep sleep (it reads 0 on every axis otherwise).
- `usr/local/bin/cosmo-phone`, `usr/lib/systemd/user/cosmo-phone.service`,
  `usr/share/applications/kr.cosmo.Phone.desktop`: the phone app.
- `usr/local/bin/cosmo-callaudio`, `usr/lib/systemd/user/cosmo-callaudio.service`,
  `usr/share/dbus-1/services/org.mobian_project.CallAudio.service`:
  CallAudio stand-in on the session bus.
- `usr/local/sbin/cosmo-codi`, `etc/systemd/system/cosmo-codi.service`
  (+ `.d/priority.conf`): cover display link with calls on the cover and the
  cover touchpad (see the tray switch above).
- `usr/local/sbin/cosmo-esim`, `usr/local/lib/cosmo-lte/aw6302.py`: eSIM
  through the AW6302 SIM switch (needs `lpac`). `usr/local/sbin/cosmo-imei`:
  show the IMEIs.
