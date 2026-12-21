#pragma once
#include <cstddef>
#include <cstdint>

namespace kt {
struct Image { uint32_t offset, packedBytes; uint16_t w, h; bool mask; };
extern const size_t maxImageBytes;
// 256 RGB565 entries (index zero is clear when masked), then w*h palette indices.
struct ArcadeArt { uint32_t offset; uint8_t x, y, w, h; bool masked; };
enum class Encoding : uint8_t { Pcm16, Mulaw };
struct Clip { uint32_t offset, bytes, rate; Encoding encoding; bool inMusicPartition = false; };
struct Word { uint16_t id, picture, clip; uint8_t length; uint8_t tiles[8]; const char *text; };
constexpr uint16_t NoClip = 65535;
extern const uint8_t *assets;
extern const size_t assetBytes;
extern const uint32_t assetCrc;
extern const Clip clips[];
extern const size_t clipCount;
extern const Word words[];
extern const size_t wordCount;
extern const size_t soundCount;
extern const uint32_t soundReviewCrc, wordReviewCrc;
extern const size_t tileCount;
extern const uint8_t tileSounds[];
extern const uint8_t tileSpellings[];
extern const uint8_t tileLetterCounts[];
extern const Image pictures[];
// Three sizes per tile: 48, 64, 80 physical pixels, antialiased coverage masks.
extern const Image letters[][3];
// In-game typography uses a common baseline and x-height (48, 64, 96 px).
extern const Image gameLetters[][3];
extern const Image labels[];
extern const Image pickerPreviews[];
extern const Image icons[];
extern const ArcadeArt horseArt[45], horseObstacles[4], horseStar, horseFieldArt[3];
extern const ArcadeArt hoopsCourtArt, hoopsBallArt, hoopsShooters[3];
extern const ArcadeArt echoDialArt, echoLights[4], echoPressedArt[4], echoGoodArt;
extern const ArcadeArt mazeBackArt, mazeFloorArt, mazeGoalArt;
extern const ArcadeArt mazeRailRows[2], mazeRailColumns[2], mazeTraps[2], mazeStarts[2], mazeMarbles[7];
extern const uint16_t chimeClip;
extern const uint16_t beepClip;
extern const uint16_t echoClips[4];
extern const uint16_t breakAnnouncementClip;
extern const uint16_t mazeAnnouncementClip, echoAnnouncementClip, hoopsAnnouncementClip;
extern const uint16_t flappyAnnouncementClip, grandPrixAnnouncementClip, horseAnnouncementClip;
extern const uint16_t arcadeSuccessClip;
extern const uint16_t arcadeMissClip;
extern const uint16_t hoopsShotClip;
extern const uint16_t hoopsBonkClip;
extern const uint16_t hoopsAirballClip;
extern const uint16_t birdFlapClip;
extern const uint16_t hoofClip;
extern const uint16_t arcadeScoreClip;
extern const uint16_t birdCrashClip;
extern const uint16_t birdTurboClip;
extern const uint16_t marbleDropClip;
extern const uint16_t raceGoClip;
extern const uint16_t raceLapClip;
extern const uint16_t raceFinalLapClip;
extern const uint16_t raceFinishClip;
extern const uint16_t raceSkidClip;
extern const uint16_t raceTurboClip;
// Loops and arcade announcements share the "music" data partition above the 16 MiB boot window.
extern const Clip musicClips[];
extern const size_t musicClipCount;
extern const size_t musicBytes;
extern const uint32_t musicCrc;
extern const uint16_t mazeMusicClip;
extern const uint16_t echoMusicClip;
extern const uint16_t hoopsMusicClip;
extern const uint16_t flappyMusicClip;
extern const uint16_t raceMusicClip;
extern const uint16_t horseMusicClip;
enum Label { Title, Listen, Read, Build, Sound, Again, Choose, Sleep, Resume,
             Muted, AudioError, Retry, Brightness, Playground, Marbles, EchoName, HoopsName,
             FlightName, RaceName, HorseName, BreakSettings, TimeForGame, GameBreak, CountLabels };
enum Icon { Headphones, Book, Blocks, CountIcons };
}
