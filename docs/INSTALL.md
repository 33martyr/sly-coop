# Install and play

Check [REQUIREMENTS.md](../REQUIREMENTS.md) first.

1. Download the zip from [Releases](https://github.com/33martyr/sly-coop/releases) and unpack the whole folder somewhere you can write to, such as Documents.
2. Open `Sly Co-op Launcher.exe`. Windows may warn you, because the files are not signed.
3. Pick Sly 2 or Sly 3 and choose your ISO once. If SafeHouse has not installed that game, the launcher unpacks it the first time (a few minutes, about 5 GB).
4. One player opens **Host a room** and presses **Host and play**. They send the room code to the others, who paste it in **Join a room** and press **Join and play**. The **Play** page is for playing alone.

## Updating to a new version

Your progress, looks and unpacked games are in the folder `local` next to the launcher. Close the game and the launcher, unpack the new version, and move the old `local` folder into the new folder before you open the new launcher.

## Friends on another PC

The room code is enough, on the same home network and over the internet. It is free, and there is nothing else to install. Everyone needs the same version of the mod. Keep the launcher open while you play: it holds the connection.

**How it works.** The two launchers find each other through a free public message service ([ntfy.sh](https://ntfy.sh)): each leaves a short sealed message with its addresses, which only somebody with the code can read. Google's and Cloudflare's public STUN servers tell each launcher its own internet address. The game then goes straight between the players, sealed with a key made from the code. There is no server of ours. Friends you play with can see your internet address, as in any direct connection, so give the code only to people you trust.

**Open rooms.** To play with anybody, the host can turn on **Let everybody join** on the Host page. The room is then in a list that everybody can search from **Join a room**. It is off unless you turn it on: strangers then see your name, and you and they can see each other's internet address. It has not been tried with strangers yet.

**When two routers do not let you through.** Some homes, and many mobile networks, change the door for every friend. The host's launcher asks the router (UPnP) to let friends in, and takes that back when the game closes. If that fails too, let another friend host, or let one of you use another network, such as home internet instead of mobile data.

**Connect by address** (for experts) is the old way, for example for [playit.gg](https://playit.gg): a **TCP** tunnel to `127.0.0.1:42950`, hosted with `127.0.0.1`. On that way what happens in the room is not sealed.

If Windows asks about the firewall, allow private networks.

## If something goes wrong

**Check files** in the launcher says what is missing. The log of your last game is in `local\profiles\...\coop.log`; attach it when you open an [issue](https://github.com/33martyr/sly-coop/issues).
