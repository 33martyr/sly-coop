# Install and play

Check [REQUIREMENTS.md](../REQUIREMENTS.md) first.

1. Download the zip from [Releases](https://github.com/33martyr/sly-coop/releases) and unpack the whole folder somewhere you can write to, such as Documents.
2. Open `Sly Co-op Launcher.exe`. Windows may warn you, because the files are not signed.
3. Pick Sly 2 or Sly 3 and choose your ISO once. If SafeHouse has not installed that game, the launcher unpacks it the first time (a few minutes, about 5 GB).
4. One player opens **Host a room** and presses **Host and play**. The others open **Join a room** and type the same code. The **Play** page is for playing alone.

## Friends on another PC

Turn on **Play with other PCs**. Everyone needs the same version of the mod.

| Way | The host | The friends |
|---|---|---|
| Same home network | Gives the address the launcher shows | Press **Search**, or type it |
| Router | Turns on **Also over the internet** | Type the address the launcher shows the host |
| Hamachi, Radmin VPN, Tailscale | Types their own address from that app | Type the same address |
| [playit.gg](https://playit.gg) | Makes a **TCP** tunnel to `127.0.0.1:42950` and hosts with `127.0.0.1` | Paste its address, like `name.ply.gg:12345` |

If Windows asks about the firewall on the host's PC, allow it. The room code is never sent in readable form, but what happens in the room is not encrypted, so play with people you trust.

## If something goes wrong

**Check files** in the launcher says what is missing. The log of your last game is in `local\profiles\...\coop.log`; attach it when you open an [issue](https://github.com/33martyr/sly-coop/issues).
