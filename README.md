# Lights And Sirens Halden 3D (LASH 3D)

An open-world, low-poly police simulator for the **PS Vita**, inspired by LSPDFR. You are unit 31-14 on patrol in a
made-up, Halden-flavoured Norwegian town: stop people and cars, run names over the radio, search, arrest, book
suspects at the station and see how the court rules on your cases.

Almost everything you read is **inside the game world** (diegetic):

| What | Where you read it |
|---|---|
| Questions, searches, fines, arrests | the **notebook** in your hand |
| Who someone is | the **ID card / driving licence** they hand you |
| Dispatch, name checks, court results | the **handheld radio** that comes up when it speaks |
| Speed of a car | the **radar gun's** own display |
| Map, street, active call | the **phone** (two-finger tap on the rear pad) and real **street signs** |
| Speed, blue lights, siren tone | the car's **speedometer** and **light/siren controller** |
| Records, reports, court, booking | the **MDT laptop** in the patrol car (lean in with SELECT or tap it) |

The only flat things on screen are a tiny aiming dot, the pause/controls page and the loading screen.

## Controls

**On foot**
- Left stick: move · Right stick: look
- **Rear touchpad tap: sprint on/off** (stamina runs out; you get out of breath)
- Rear swipe left / right: radar gun / phone · Rear swipe down: crouch · Rear swipe up: radio (take a call)
- Two-finger rear tap: phone map
- X: talk / stop someone / act · Triangle: get in the car · R: use the radar gun · L: aim
- The d-pad does the same as the rear swipes (handy on a PS TV)

**In the patrol car**
- Left stick steer · R accelerate · L brake / reverse · Right stick: look around the cabin
- Circle or rear swipe up: blue lights · Rear tap or d-pad up: siren · Rear swipe left/right: siren tone (wail, yelp, hi-lo)
- Square: horn · SELECT or tap the laptop: lean in to the MDT (L/R change page, touch works too)
- X at the station's yellow booking bay with a prisoner: booking · Triangle: get out

Resting your fingers on the rear pad does nothing: only short taps and quick swipes count.

## What you can do

- **Patrol** a streamed open world: houses, flats, shops, park, church, the police station, harbour, forests and fields.
- **Stop people**: ask for ID, the radio name check (warrants, licence status), search (stolen goods, drugs, knives,
  burglary tools), breath tests, forelegg (on-the-spot fine), arrest, let go. Some run: sprint after them and tackle.
- **Traffic stops**: clock speeders with the radar gun, follow with blue lights on and they pull over (some flee:
  pursuit). Run plates from the MDT (stolen, registration, insurance, owner).
- **Callouts** from dispatch: shoplifting, assault, suspicious person, speeding, stolen car, drunk driver.
  You get a description and a search area, not a magic marker.
- **Booking and court**: escort the prisoner to the car, drive to the station bay, pick charges on the MDT. Every
  person has a hidden truth; the court weighs each charge on whether it really happened and whether you had
  evidence. Results: guilty (fine / days), not guilty, dropped, or a complaint against you if you charged an
  innocent person. Guilty pleas get a third off. Your standing goes up or down.
- **Radio requests** (rear swipe up on foot, d-pad down in the car): backup unit (an officer who chases and
  catches runners), prisoner transport van (hand the prisoner over, then book them from any MDT) and a tow
  truck (parked cars go to the impound lot).
- **Halden landmarks**: the Tista river with bridges on every crossing road, and Fredriksten fortress on its hill.
- **Day and night** (1 real minute = 12 game minutes, shift starts 08:00) with street lamps, headlights and
  glowing blue lights; **weather**: clear, cloudy, rain, snow.
- **Voice lines** recorded with ElevenLabs: dispatch over the radio (radio-filtered) and people you stop.
- Traffic gives way at junctions (to the right, as in Norway); hitting people with the car costs you;
  runners flee along the streets.
- **Police station you can walk into**: the shift starts in the locker room (X at the lockers: shift report and
  save), lobby, cells, and a booking desk: walk a prisoner to it, they go to a cell and you book them on the terminal.
- **Questions** in the notebook (where are you going, anything illegal, have you been drinking...). Liars get nervous.
- **More callouts**: burglary (with evidence at the house), domestic dispute (take the victim's statement), traffic
  accident (two crashed cars, check both drivers), missing person (find them, take them home).
- **Evidence**: bag crowbars and stolen goods at scenes, lift fingerprints and the lab names the suspect (wanted if they got away).
- **Pursuits**: fleeing cars swerve round traffic; PIT them (nudge a back corner at speed) or ask the radio for a spike strip.
- **Night**: windows light up; walk animation for people; the shift (clock, weather, where you are) is saved.
- **Career**: experience from convictions, fines and arrests gives ranks (Politibetjent 1 up to Politiforstebetjent).
  Ranks unlock the unmarked car, the van and the dog unit (the dog sniffs for drugs). Pick at the lockers.
- **Partner**: take a ride-along partner at the lockers. They sit next to you, get out with you, chase runners and chat.
- **Forelegg printer**: the ticket prints out, you hand it over, they sign it (or refuse and it goes to court).
- **Smarter traffic**: cars pull aside for your siren, use indicators and hazards, pass parked cars.
- **Car damage**: crashes make the car slower and pull to one side, then smoke; park in the station bay to repair.
- **Town life**: buses with stops, cyclists, the Halden ferry crossing the harbour, birds, gulls and traffic hum.
- **Less pop-in**: a cheap outline of the whole town is drawn beyond the loaded chunks.
- **Settings** on the pause screen: invert look, look speed, swipe sensitivity, volume, voice volume, quality, rear touchpad on/off.
- **Svinesund**: the E6 leaves town over the fjord on the arch bridge to the Swedish customs station. Stand at
  the booth and cars stop for checks; search cars for smuggled spirits (Tolloven).
- **Helicopter** from the radio: follows pursuits and runners, shows them on your maps, searchlight at night.
- **Phone camera**: R with the phone up takes photos of evidence, suspects and plates; they count as exhibits.
- **Working week**: end your shift at the lockers to get paid and come back the next morning; five days on, two off.
- **Tutorial**: your first shift, your partner talks you through walking, sprinting, the car, the MDT and the radio.
- **Driving**: the car slides when you push it; Square is the handbrake (handbrake turns); horn is a two-finger rear tap.
- **Smarter suspects**: they double back, hide when out of sight, and give up when you stay on them or they're worn out.
- **Busier town**: people window-shopping and sitting on park benches.
- Records and court cases are saved in `ux0:data/LASH3D/`.
- Hidden stats (FPS, quality, chunks): hold L + R and press START. Quality drops automatically if the Vita
  can't keep 27 fps.

### Voice clips
Put the two ElevenLabs takes through `tools/split_voice.py dispatch.mp3 civilian.mp3 voice/` (needs ffmpeg).
It writes `voice/v00.raw ...`; the Vita build packs whatever is in `voice/`.

## How it stays fast on the Vita

- **Chunk streaming:** the world is a grid of 64 m chunks generated from their position. A worker thread builds
  meshes in the background; the main thread only uploads finished ones (3 per frame), so there are no hitches.
  Only 7 x 7 chunks are kept; fog hides the edge.
- **Culling and detail levels:** chunks behind the camera are skipped; windows, signs, text and lane paint are a
  separate detail mesh only drawn within 95 m.
- **No textures, no lighting:** every face gets its shade once when it's built (flat low-poly look), so drawing is
  just coloured vertices from GPU buffers. One font texture draws every screen in the game.
- **Small actor pools** (22 people, 12 cars) recycled around you. Sound is made in code; nothing to load.

## Building

Pushing to GitHub builds everything with GitHub Actions (`.github/workflows/build.yml`):
- `vita`: VitaSDK + vitaGL -> `LASH3D.vpk` (artifact, and a release on `main`)
- `test`: the same game code on Linux, run headless with software OpenGL. It plays a scripted shift (gestures,
  ID, search, arrest, booking, court, traffic stop, streaming) and uploads screenshots.

Locally: `make pc` (SDL2 + OpenGL, for trying it on a computer) or `make test`.

## Layout

```
src/world.c    chunks, streaming thread, town layout, collision
src/mesh.c     low-poly building blocks, 3D text, GPU buffers
src/models.c   people, cars, the patrol car and cockpit, items in hand
src/actors.c   pedestrians and traffic AI, pull-overs, pursuits
src/player.c   on foot and driving, buttons and rear-touch gestures
src/gesture.c  rear touchpad tap / swipe detection
src/ui.c       notebook, ID card, radio + radio menu, radar, phone, MDT, booking, callouts
src/env.c      day/night, lamps, headlights, blue light glow, rain and snow
src/voice.c    voice clip playback (radio filter for dispatch)
src/career.c   ranks, unlockable cars, partner, police dog
src/records.c  people, vehicles, charges, reports, court
src/audio.c    siren, horn, engine, radio chirp, breathing
src/main_vita.c / main_pc.c   platforms;  tests/headless.c   the scripted test
```
