# Klanktuin

<img src="docs/hardware/klanktuin-in-hand.jpg" align="left" width="42%" hspace="32" alt="The watch in a child's hand, showing Bouw: a palm tree picture above the tiles p, m, l and a">

Klanktuin is a Dutch reading game for the
**[Waveshare ESP32-S3-Touch-AMOLED-1.75C](https://docs.waveshare.com/ESP32-S3-Touch-AMOLED-1.75C)**
watch. It's for children aged 5–8 who are starting to sound out words. All 350
words, their pictures and recordings fit on the watch, so you can play offline.

<br clear="all">
<br>

There are three modes to play, and each one fills the round screen:

<p align="center">
  <img src="docs/screenshots/luister.png" width="30%" alt="Luister: choose between ei, k, f and n">
  <img src="docs/screenshots/lees.png" width="30%" alt="Lees: match mond to one of four pictures">
  <img src="docs/screenshots/bouw.png" width="30%" alt="Bouw: spell palm from four shuffled tiles">
</p>

In **Luister**, you hear a sound and tap the tile that makes it. Sometimes
that's one letter, like *k*. Sometimes it's two, like *ei*.

**Lees** and **Bouw** work in opposite directions. In Lees, you read *mond*
and look for the picture of a mouth. In Bouw, you see a palm tree and put
*p*, *a*, *l* and *m* in order. If you get stuck, the watch says the next
sound. When you finish, you hear the whole word.

## Speeltuin

Every five minutes of practice, the watch opens the next game for a two-minute
break. You can finish your turn before the next word comes up.

<p align="center">
  <img src="docs/screenshots/knikkers.png" width="30%" alt="Knikkers: a marble in a wooden maze">
  <img src="docs/screenshots/echo.png" width="30%" alt="Echo: four coloured buttons around a round counter">
  <img src="docs/screenshots/hoops.png" width="30%" alt="Hoops: a basketball shot from the free-throw line">
</p>

Tilt the watch to guide a marble through **Knikkers**, repeat a sequence of
lights and sounds in **Echo**, or time a free throw in **Hoops**.

<p align="center">
  <img src="docs/screenshots/flappy-bird.png" width="30%" alt="Flappy Bird: flying between pipes at sunset">
  <img src="docs/screenshots/grand-prix.png" width="30%" alt="Grand Prix: racing through a pine forest">
  <img src="docs/screenshots/galop.png" width="30%" alt="Galop! A horse jumping a hurdle">
</p>

Tap to fly between the pipes in **Flappy Bird**, steer with your wrist in
**Grand Prix**, or jump the hurdles in **Galop!**

## Run it on a watch

Klanktuin replaces the firmware on the
**[Waveshare ESP32-S3-Touch-AMOLED-1.75C](https://docs.waveshare.com/ESP32-S3-Touch-AMOLED-1.75C)**
with 32 MiB flash. The [setup guide](docs/guide.md) covers USB installation,
controls, break timers and the optional Gemini voice tutor.

See [AGENTS.md](AGENTS.md) for development notes and [credits](content/PROVENANCE.md)
for the recordings and Twemoji artwork (CC BY 4.0).
