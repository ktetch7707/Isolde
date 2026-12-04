# Cast on local network

Open **Settings → Network → Cast on local network** on the Isolde box. Cast starts off. Set the TV and phone passwords before turning it on, or use the generated passwords. The two passwords can be the same. Isolde keeps them in memory for the current profile session.

Use **TV view** and **Phone remote** to select either service independently. To use just one, select it, turn the other off, and turn on **Cast on local network**. You can change either selection while Cast is running. Turning off TV view closes its stream immediately. Turning off Phone remote rejects further commands. Turn a view off to edit its password.

Network settings shows the two local HTTPS addresses, the usernames and passwords, and the certificate fingerprint. On the TV, open the address ending in `/tv/` and sign in as `tv`. After leaving Network settings on the box, choose **Start TV view** and **Full screen** in the TV browser. The TV receives the Isolde display and local audio through an H.264/AAC stream. Only one TV stream is active at a time.

On the phone, open the address ending in `/remote/` and sign in as `remote`. The buttons control the same Isolde session you see on the TV. Cast pauses video when Network settings shows the pairing details. Start the TV view again after leaving that page.

Use the displayed SHA-256 fingerprint to verify the local certificate before entering a password. Each browser must support trusting the box’s self-signed certificate. Cast requires a private IPv4 Ethernet or Wi-Fi address on the Linux appliance. TV view also requires a local X11 display, PulseAudio-compatible output, and browser support for fragmented MP4 playback.

The listener binds to one physical LAN interface and its private address, accepts IPv4 peers on that interface’s subnet, and sends replies with a one-hop TTL. Cast uses no discovery, relay, cloud service or router configuration. Leave the Cast port unforwarded and keep it out of proxies and tunnels. Turning Cast off disconnects browsers and stops capture. Switching profiles or restarting Isolde also turns it off.
