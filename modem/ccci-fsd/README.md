# ccci-fsd

Modem NVRAM file service for the MT6739 CCCI `ccci_fs` port, used by the AGM M7 NixOS and LineageOS ports.

```
ccci-fsd /dev/ccci_fs <data dir>
```

The protocol is in [CCCI-FS.md](https://github.com/itsvic-dev/nixos-agm-m7/blob/main/docs/CCCI-FS.md).

- NixOS: `package.nix`.
- LineageOS: `Android.bp`, check out as `external/ccci-fsd`.

## Cosmo Communicator

Used unchanged in protocol on the Cosmo's MT6771 modem (`/dev/ccci_fs` from
the `cosmo-md1` driver), started by `cosmo-lte` in a systemd sandbox on a
copy of the unit's NVRAM in `/var/lib/ccci-fs/data`. One change: the read
loop retries on `EINTR`, which system sleep (freezer) delivers; before, the
daemon exited and the modem lost its file service.
