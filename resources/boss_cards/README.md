# Boss cards

A prepared card here replaces the drawn background and frame of the Wingman player cards of this boss. The addon adds the dark gradient and the stats, so the picture needs no texts. Its frame stays as it is.

- File name: the name of the boss from the list below, as `.png` or `.jpg`, for example `Cardinal Adina.png`. For any other file name, add a line to `CARD_FILE_NAMES` in `cmake/CardPictures.cmake`, there a file can also be used for more than one boss.
- Format: portrait, 2:3, at least 1200 x 1800. The frame at the edges is 34 pixels wide at 1664, as in the first cards, so that the gradient stays inside of it. The corners around the frame are cut off.
- The build makes the pictures smaller. In a picture that is too short for 2:3, the dark part below the boss is stretched.
- Then build the addon again, there is nothing else to do.

## Names

- Aetherblade Hideout
- Arkk
- Artsariiv
- Boneskinner
- Cairn
- Cardinal Adina
- Cardinal Sabir
- Cold War
- Conjured Amalgamate
- Cosmic Observatory
- Dark Ai
- Decima
- Deimos
- Dhuum
- Elemental Ai
- Ensolyss
- Eparch
- Fraenir of Jormag
- Freezie
- Gorseval
- Greer
- Harvest Temple
- Kaineng Overlook
- Kanaxai
- Keep Construct
- Kela
- MAMA
- Matthias
- Mursaat Overseer
- Old Lion's Court
- Qadim
- Qadim the Peerless
- Sabetha
- Samarog
- Shiverpeaks Pass
- Siax
- Skorvald
- Slothasor
- Soulless Horror
- Statues of Grenth
- Temple of Febe
- Twin Largos
- Ura
- Vale Guardian
- Vloxx
- Voice and Claw of the Fallen
- Whisper of Jormag
- Whispering Shadow
- Xera
- Xunlai Jade Junkyard
