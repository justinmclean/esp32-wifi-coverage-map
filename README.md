# ESP32 Wi-Fi Coverage Map

An M5Stack CoreS3 that maps your Wi-Fi around the house. Walk somewhere, tap where you are
on the screen's grid, and it marks the signal there; between the dots it fills in a heat
map, green for strong through yellow and orange to red for dead spots. It only listens and
joins no network.

![](docs/map.png)

## How it works

- **The signal.** It scans for your network over and over (passive scans: it listens for
  the beacons routers send about ten times a second, and sends nothing). With a mesh, it
  takes whichever router is strongest where you are. Each reading is the average of the
  last three scans, about 5 seconds.
- **Where you are.** The CoreS3 has no way to know, so you tell it: the grid is a rough
  floor plan, and you tap your spot on it.
- **The map.** Each spot between the dots takes the signal of the dots near it, closer
  dots counting more, and fades out away from them.
- **What it means.** The top line says what the signal is good for:

| Signal | Means |
|---|---|
| -60 dBm or better | Strong: anything works |
| -60 to -67 | Good: video calls are fine |
| -67 to -72 | Fair: browsing, but video may stutter |
| -72 to -80 | Weak: drops out |
| Below -80, or not heard | Dead spot |

It only sees 2.4 GHz, which reaches further than 5 GHz: a spot that is fair here is
probably weak on 5 GHz.

## Run it

Needs [PlatformIO](https://platformio.org). From `firmware/`:

```bash
pio run -t upload
```

On first start, tap your network in the list; **Network** changes it (and clears the map).
The CoreS3 SE has no battery, so take it around on a power bank. In each spot wait about 5
seconds for the reading to settle, then tap where you are. **Undo** removes the last dot,
**Clear** all of them. The dots are kept when it is switched off.

Over serial (115200), `log` prints each scan and dot, `shot` sends the screen to
`tools/screenshot.py`, and `tap X Y` touches the screen there.

## Licence

MIT (`LICENSE`).
