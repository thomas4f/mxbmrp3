# Achievements

Every achievement in the plugin, with its tiers worded the way the toast words them (a one-shot has one). **MX Bikes only.**

A **Hidden** row does not appear in Settings > Achievements until it is earned, and the groups marked *(does not count towards progress)* sit outside the Unlocked figure and the Completion rows. The leading number is a row's place in its GROUP; a row switched off reads **off** instead.

<sub>Generated from `mxbmrp3/core/achievements.h` by `tests/unit/test_achievements.cpp` - do not edit. Run the unit gate and copy `/tmp/achievements.new.md` over this file.</sub>

## Mileage

| # | Id | Icon | Achievement | Bronze | Silver | Gold | Platinum |
|--:|---|---|---|---|---|---|---|
| 1 | `distance` | <img src="../assets/icons/road.svg" width="28" height="28" alt="" title="road"> | Long Hauler | Ride 100km in total | Ride 1,000km in total | Ride 5,000km in total | Ride 25,000km in total |
| 2 | `ride_time` | <img src="../assets/icons/clock.svg" width="28" height="28" alt="" title="clock"> | Seat Time | Spend 10h on track | Spend 100h on track | Spend 500h on track | Spend 1,000h on track |
| 3 | `laps` | <img src="../assets/icons/repeat.svg" width="28" height="28" alt="" title="repeat"> | Lap Counter | Complete 100 laps | Complete 500 laps | Complete 2,000 laps | Complete 5,000 laps |
| 4 | `gear_shifts` | <img src="../assets/icons/gear.svg" width="28" height="28" alt="" title="gear"> | Shift Happens | Shift 1,000 times | Shift 10,000 times | Shift 100,000 times | Shift 1,000,000 times |
| 5 | `session_laps` | <img src="../assets/icons/person-running.svg" width="28" height="28" alt="" title="person-running"> | Marathon | Ride a 10K in a session | Ride a half marathon in a session | Ride a marathon in a session | Ride an ultramarathon in a session |
| 6 | `session_time` | <img src="../assets/icons/motorcycle.svg" width="28" height="28" alt="" title="motorcycle"> | Iron Butt | Ride 1h in one day (@soulberg3) | Ride 2h in one day (@soulberg3) | Ride 4h in one day (@soulberg3) | Ride 8h in one day (@soulberg3) |
| 7 | `track_laps` | <img src="../assets/icons/location-dot.svg" width="28" height="28" alt="" title="location-dot"> | Local Hero | Complete 50 laps at one track | Complete 250 laps at one track | Complete 500 laps at one track | Complete 1,000 laps at one track |
| 8 | `bike_km` | <img src="../assets/icons/heart.svg" width="28" height="28" alt="" title="heart"> | Loyal | One bike, 100km (@BLAND525) | One bike, 500km (@BLAND525) | One bike, 2,500km (@BLAND525) | One bike, 5,000km (@BLAND525) |

## Racing

| # | Id | Icon | Achievement | Bronze | Silver | Gold | Platinum |
|--:|---|---|---|---|---|---|---|
| 1 | `races` | <img src="../assets/icons/flag-checkered.svg" width="28" height="28" alt="" title="flag-checkered"> | Racer | Finish a race | Finish 10 races | Finish 100 races | Finish 500 races |
| 2 | `wins` | <img src="../assets/icons/trophy.svg" width="28" height="28" alt="" title="trophy"> | Winner | Win a race | Win 10 races | Win 50 races | Win 150 races |
| 3 | `podiums` | <img src="../assets/icons/ranking-star.svg" width="28" height="28" alt="" title="ranking-star"> | Podium Regular | Finish on the podium | Finish on the podium 25 times | Finish on the podium 100 times | Finish on the podium 300 times |
| 4 | `lapped_field` | <img src="../assets/icons/crown.svg" width="28" height="28" alt="" title="crown"> | Lapped the Field | Win with every rider at least a lap down | - | - | - |
| 5 | `fastest_laps` | <img src="../assets/icons/fire.svg" width="28" height="28" alt="" title="fire"> | Hot Lapper | Set the fastest lap in a race | Set the fastest lap in 10 races | Set the fastest lap in 50 races | Set the fastest lap in 200 races |
| 6 | `rain_races` | <img src="../assets/icons/cloud-showers-heavy.svg" width="28" height="28" alt="" title="cloud-showers-heavy"> | Mudder | Finish a race in the rain | Finish 5 races in the rain | Finish 15 races in the rain | Finish 25 races in the rain |
| 7 | `big_grids` | <img src="../assets/icons/people-group.svg" width="28" height="28" alt="" title="people-group"> | Crowd Surfer | Finish a race on a 20+ rider grid | Finish 10 races on a 20+ rider grid | Finish 50 races on a 20+ rider grid | Finish 150 races on a 20+ rider grid |
| 8 | `holeshots` | <img src="../assets/icons/right-from-bracket.svg" width="28" height="28" alt="" title="right-from-bracket"> | Holeshot-ish | Lead at the first split | Lead at the first split in 10 races | Lead at the first split in 50 races | Lead at the first split in 150 races |
| 9 | `charger` | <img src="../assets/icons/caret-up.svg" width="28" height="28" alt="" title="caret-up"> | Charger | Climb 5 places from the first split | Climb 10 places from the first split | Climb 15 places from the first split | Climb 20 places from the first split |
| 10 | `last_lap_pass` | <img src="../assets/icons/circle-arrow-up.svg" width="28" height="28" alt="" title="circle-arrow-up"> | Last Gasp | Pass on the last lap | Pass on the last lap in 10 races | Pass on the last lap in 50 races | Pass on the last lap in 150 races |
| 11 | `survivor` | <img src="../assets/icons/star-of-life.svg" width="28" height="28" alt="" title="star-of-life"> | Survivor | Finish a race where a quarter quit | Finish 5 races where a quarter quit | Finish 15 races where a quarter quit | Finish 40 races where a quarter quit |
| 12 | `roost` | <img src="../assets/icons/wind.svg" width="28" height="28" alt="" title="wind"> | Roost | Ride 5min in a rider's wake | Ride 30min in a rider's wake | Ride 2h in a rider's wake | Ride 5h in a rider's wake |
| 13 | `photo_finish` | <img src="../assets/icons/camera.svg" width="28" height="28" alt="" title="camera"> | Photo Finish | Win a race by under a tenth | - | - | - |
| 14 | `sandbagger` | <img src="../assets/icons/weight-hanging.svg" width="28" height="28" alt="" title="weight-hanging"> | Sandbagger | Set a PB on the last lap of a race | - | - | - |
| 15 | `fumes` | <img src="../assets/icons/water.svg" width="28" height="28" alt="" title="water"> | Running on Fumes | Finish a race on 1% of a tank or less | - | - | - |
| 16 | `rush_hour` | <img src="../assets/icons/traffic-light.svg" width="28" height="28" alt="" title="traffic-light"> | Rush Hour | Lap other riders 5 times | Lap other riders 25 times | Lap other riders 100 times | Lap other riders 500 times |
| 17 | `back_from_dead` | <img src="../assets/icons/heart-pulse.svg" width="28" height="28" alt="" title="heart-pulse"> | Back From the Dead | Win a race after two or more crashes | - | - | - |
| 18 | `nemesis` | <img src="../assets/icons/user-ninja.svg" width="28" height="28" alt="" title="user-ninja"> | Nemesis | Finish beside a rival thrice in a sitting | - | - | - |
| 19 | `underdog` | <img src="../assets/icons/dog.svg" width="28" height="28" alt="" title="dog"> | Underdog | Finish on MX2 against a mostly MX1 grid | - | - | - |
| 20 | `above_your_weight` | <img src="../assets/icons/hand-fist.svg" width="28" height="28" alt="" title="hand-fist"> | Above Your Weight | Win on MX2 against a mostly MX1 grid | - | - | - |

## Consistency

| # | Id | Icon | Achievement | Bronze | Silver | Gold | Platinum |
|--:|---|---|---|---|---|---|---|
| 1 | `clean_races` | <img src="../assets/icons/shield.svg" width="28" height="28" alt="" title="shield"> | Rubber Side Down | Finish a race without crashing | Finish 5 races without crashing | Finish 15 races without crashing | Finish 25 races without crashing |
| 2 | `penalty_free` | <img src="../assets/icons/clipboard-check.svg" width="28" height="28" alt="" title="clipboard-check"> | Clean Sheet | Go 5 races in a row penalty-free | Go 10 races in a row penalty-free | Go 15 races in a row penalty-free | Go 25 races in a row penalty-free |
| 3 | `wire_to_wire` | <img src="../assets/icons/arrow-right.svg" width="28" height="28" alt="" title="arrow-right"> | Wire to Wire | Win a race leading every lap | Win 5 races leading every lap | Win 10 races leading every lap | Win 25 races leading every lap |
| 4 | `perfect_race` | <img src="../assets/icons/hat-wizard.svg" width="28" height="28" alt="" title="hat-wizard"> | Perfect Race | Holeshot, every lap led, fastest lap, win | - | - | - |
| 5 | `clean_laps` | <img src="../assets/icons/hand-sparkles.svg" width="28" height="28" alt="" title="hand-sparkles"> | Spotless | 5 laps in a row, crash/penalty free | 15 laps in a row, crash/penalty free | 30 laps in a row, crash/penalty free | 50 laps in a row, crash/penalty free |
| 6 | `metronome` | <img src="../assets/icons/equals.svg" width="28" height="28" alt="" title="equals"> | Metronome | Five laps in a row, all within a tenth | - | - | - |
| 7 | `steady_hands` | <img src="../assets/icons/hand.svg" width="28" height="28" alt="" title="hand"> | Steady Hands | Ride 30min without crashing | - | - | - |
| 8 | `slalom` | <img src="../assets/icons/person-skiing.svg" width="28" height="28" alt="" title="person-skiing"> | Slalom | Ride past 25 fallen riders | Ride past 100 fallen riders | Ride past 500 fallen riders | Ride past 1,500 fallen riders |

## Variety

| # | Id | Icon | Achievement | Bronze | Silver | Gold | Platinum |
|--:|---|---|---|---|---|---|---|
| 1 | `tracks` | <img src="../assets/icons/globe.svg" width="28" height="28" alt="" title="globe"> | Globetrotter | Ride 5 different tracks | Ride 25 different tracks | Ride 50 different tracks | Ride 100 different tracks |
| 2 | `bikes` | <img src="../assets/icons/gem.svg" width="28" height="28" alt="" title="gem"> | Collector | Ride 3 different bikes | Ride 10 different bikes | Ride 25 different bikes | Ride 50 different bikes |
| 3 | `personal_bests` | <img src="../assets/icons/star.svg" width="28" height="28" alt="" title="star"> | Personal Best | Set a personal best | Set 10 personal bests | Set 100 personal bests | Set 500 personal bests |
| 4 | `pb_leaps` | <img src="../assets/icons/arrow-trend-up.svg" width="28" height="28" alt="" title="arrow-trend-up"> | Leap Forward | Beat a PB by a second or more | Beat 10 PBs by a second or more | Beat 50 PBs by a second or more | Beat 100 PBs by a second or more |
| 5 | `regular` | <img src="../assets/icons/calendar-days.svg" width="28" height="28" alt="" title="calendar-days"> | Regular | Show up on 7 different days | Show up on 30 different days | Show up on 100 different days | Show up on 365 different days |
| 6 | `day_streak` | <img src="../assets/icons/chart-line.svg" width="28" height="28" alt="" title="chart-line"> | On a Roll | Show up 3 days in a row | Show up 4 days in a row | Show up 5 days in a row | Show up 7 days in a row |
| 7 | `servers` | <img src="../assets/icons/server.svg" width="28" height="28" alt="" title="server"> | Well Travelled | Join 5 different servers | Join 10 different servers | Join 25 different servers | Join 50 different servers |
| 8 | `bike_classes` | <img src="../assets/icons/layer-group.svg" width="28" height="28" alt="" title="layer-group"> | Class Act | Ride bikes from 2 classes (@Aiden) | Ride bikes from 3 classes (@Aiden) | Ride bikes from 4 classes (@Aiden) | Ride bikes from 5 classes (@Aiden) |

## Air

| # | Id | Icon | Achievement | Bronze | Silver | Gold | Platinum |
|--:|---|---|---|---|---|---|---|
| 1 | `air_miles` | <img src="../assets/icons/cloud.svg" width="28" height="28" alt="" title="cloud"> | Frequent Flyer | Spend 2h in the air | Spend 15h in the air | Spend 50h in the air | Spend 100h in the air |
| 2 | `air_distance` | <img src="../assets/icons/suitcase.svg" width="28" height="28" alt="" title="suitcase"> | Air Miles | Cover 1.0km through the air | Cover 10km through the air | Cover 50km through the air | Cover 150km through the air |
| 3 | `air_height` | <img src="../assets/icons/rocket.svg" width="28" height="28" alt="" title="rocket"> | To the Moon | Climb 1.0km in jumps | Climb 5.0km in jumps | Climb 20km in jumps | Climb 50km in jumps |
| 4 | `fmx_airtime` | <img src="../assets/icons/parachute-box.svg" width="28" height="28" alt="" title="parachute-box"> | Hang Time | Stay airborne 2.0s and land it | Stay airborne 3.0s and land it | Stay airborne 4.0s and land it | Stay airborne 5.0s and land it |
| 5 | `jump_distance` | <img src="../assets/icons/ruler-horizontal.svg" width="28" height="28" alt="" title="ruler-horizontal"> | Gap Jumper | Land a 10m jump | Land a 30m jump | Land a 60m jump | Land a 100m jump |
| 6 | `jump_height` | <img src="../assets/icons/ruler-vertical.svg" width="28" height="28" alt="" title="ruler-vertical"> | Sent It | Reach 5m above takeoff and land it | Reach 10m above takeoff and land it | Reach 18m above takeoff and land it | Reach 25m above takeoff and land it |
| 7 | `leapfrog` | <img src="../assets/icons/frog.svg" width="28" height="28" alt="" title="frog"> | Leapfrog | Jump over a rider | Jump over 5 riders | Jump over 25 riders | Jump over 100 riders |
| 8 | `feather_touch` | <img src="../assets/icons/feather.svg" width="28" height="28" alt="" title="feather"> | Feather Touch | Land 10 jumps of 25m under 10G | Land 100 jumps of 25m under 10G | Land 500 jumps of 25m under 10G | Land 2,500 jumps of 25m under 10G |

## Freestyle

| # | Id | Icon | Achievement | Bronze | Silver | Gold | Platinum |
|--:|---|---|---|---|---|---|---|
| 1 | `fmx_tricks` | <img src="../assets/icons/wand-magic-sparkles.svg" width="28" height="28" alt="" title="wand-magic-sparkles"> | Show-off | Land 10 freestyle tricks | Land 100 freestyle tricks | Land 1,000 freestyle tricks | Land 10,000 freestyle tricks |
| 2 | `fmx_points` | <img src="../assets/icons/certificate.svg" width="28" height="28" alt="" title="certificate"> | Style Points | Score 1,000 FMX points | Score 10,000 FMX points | Score 100,000 FMX points | Score 500,000 FMX points |
| 3 | `fmx_chain` | <img src="../assets/icons/link.svg" width="28" height="28" alt="" title="link"> | Chain Reaction | Score 250 points in one chain | Score 750 points in one chain | Score 1,500 points in one chain | Score 2,500 points in one chain |
| 4 | `fmx_kinds` | <img src="../assets/icons/list-check.svg" width="28" height="28" alt="" title="list-check"> | Trick Collector | Land 4 kinds of freestyle trick | Land 8 kinds of freestyle trick | Land 12 kinds of freestyle trick | Land 15 kinds of freestyle trick |
| 5 | `fmx_wheelie_km` | <img src="../assets/icons/route.svg" width="28" height="28" alt="" title="route"> | One-Wheel Tour | Ride 1.0km on the back wheel | Ride 10km on the back wheel | Ride 50km on the back wheel | Ride 100km on the back wheel |
| 6 | `tyre_shredder` | <img src="../assets/icons/tornado.svg" width="28" height="28" alt="" title="tornado"> | Tyre Shredder | 1min in burnouts and drifts | 10min in burnouts and drifts | 30min in burnouts and drifts | 1h in burnouts and drifts |

## Tricks

| # | Id | Icon | Achievement | Bronze | Silver | Gold | Platinum |
|--:|---|---|---|---|---|---|---|
| 1 | `fmx_backflips` | <img src="../assets/icons/arrow-rotate-left.svg" width="28" height="28" alt="" title="arrow-rotate-left"> | Flipper | Land a backflip (@Lynds) | Land 10 backflips (@Lynds) | Land 50 backflips (@Lynds) | Land 100 backflips (@Lynds) |
| 2 | `fmx_wheelie` | <img src="../assets/icons/wheelie.svg" width="28" height="28" alt="" title="wheelie"> | Wheelie King | Land a 5.0s wheelie | Land a 10.0s wheelie | Land a 20.0s wheelie | Land a 30.0s wheelie |
| 3 | `fmx_whips` | <img src="../assets/icons/whip-right.svg" width="28" height="28" alt="" title="whip-right"> | Whip It | Land 10 whips | Land 100 whips | Land 500 whips | Land 2,500 whips |
| 4 | `fmx_scrubs` | <img src="../assets/icons/arrow-right-arrow-left.svg" width="28" height="28" alt="" title="arrow-right-arrow-left"> | Scrubber | Land 10 scrubs | Land 100 scrubs | Land 500 scrubs | Land 2,500 scrubs |
| 5 | `fmx_oppos` | <img src="../assets/icons/turn-up.svg" width="28" height="28" alt="" title="turn-up"> | Oppo | Land an oppo | Land 10 oppos | Land 100 oppos | Land 500 oppos |
| 6 | `fmx_endos` | <img src="../assets/icons/endo.svg" width="28" height="28" alt="" title="endo"> | Endo | Land a 3.0s endo or stoppie | - | - | - |
| 7 | `fmx_turn_downs` | <img src="../assets/icons/turn-down.svg" width="28" height="28" alt="" title="turn-down"> | Turn Down | Land a turn down | Land 10 turn downs | Land 100 turn downs | Land 500 turn downs |
| 8 | `fmx_frontflips` | <img src="../assets/icons/arrow-rotate-right.svg" width="28" height="28" alt="" title="arrow-rotate-right"> | Somersault | Land a frontflip | Land 3 frontflips | Land 13 frontflips | Land 25 frontflips |

## Completion (does not count towards progress)

| # | Id | Icon | Achievement | Bronze | Silver | Gold | Platinum |
|--:|---|---|---|---|---|---|---|
| 1 | `all_bronze` | <img src="../assets/icons/medal.svg" width="28" height="28" alt="" title="medal"> | Bronze Sweep | Counted achievements earned | - | - | - |
| 2 | `all_silver` | <img src="../assets/icons/medal.svg" width="28" height="28" alt="" title="medal"> | Silver Sweep | Counted achievements at Silver or max | - | - | - |
| 3 | `all_gold` | <img src="../assets/icons/medal.svg" width="28" height="28" alt="" title="medal"> | Gold Sweep | Counted achievements at Gold or max | - | - | - |
| 4 | `all_platinum` | <img src="../assets/icons/medal.svg" width="28" height="28" alt="" title="medal"> | Platinum Sweep | Counted achievements maxed out | - | - | - |

## Misfortune (does not count towards progress)

| # | Id | Icon | Achievement | Bronze | Silver | Gold | Platinum |
|--:|---|---|---|---|---|---|---|
| 1 | `crashes` | <img src="../assets/icons/user-injured.svg" width="28" height="28" alt="" title="user-injured"> | Skill Issue | Crash 1,000 times in total | - | - | - |
| 2 | `penalties` | <img src="../assets/icons/triangle-exclamation.svg" width="28" height="28" alt="" title="triangle-exclamation"> | Rule Bender | Collect 100 penalties (@Froxy) | - | - | - |
| 3 | `penalty_time` | <img src="../assets/icons/hourglass.svg" width="28" height="28" alt="" title="hourglass"> | Time Served | Serve 10min of penalty time | - | - | - |
| 4 | `so_close` | <img src="../assets/icons/poo.svg" width="28" height="28" alt="" title="poo"> | So Close | Lose a race by under a tenth | - | - | - |
| 5 | `back_marker` | <img src="../assets/icons/road-barrier.svg" width="28" height="28" alt="" title="road-barrier"> | Back Marker | Finish a race at least a lap down | - | - | - |
| 6 | `chain_lost` | <img src="../assets/icons/link-slash.svg" width="28" height="28" alt="" title="link-slash"> | Weakest Link | Crash out of a 2,500-point chain | - | - | - |
| 7 | `ninety_nine` | <img src="../assets/icons/skull-crossbones.svg" width="28" height="28" alt="" title="skull-crossbones"> | 99 Problems | Crash counter hits 99 (@TheRealSliX) | - | - | - |
| 8 | `rage_quit` | <img src="../assets/icons/door-open.svg" width="28" height="28" alt="" title="door-open"> | Rage Quit | Retire from a race before the finish | - | - | - |
| 9 | `bakers_dozen` | <img src="../assets/icons/bread-slice.svg" width="28" height="28" alt="" title="bread-slice"> | Baker's Dozen | Crash 13 times in one session | - | - | - |
| 10 | `ran_dry` | <img src="../assets/icons/person-hiking.svg" width="28" height="28" alt="" title="person-hiking"> | Long Walk Home | Run out of fuel out on track | - | - | - |
| 11 | `peak_g` | <img src="../assets/icons/explosion.svg" width="28" height="28" alt="" title="explosion"> | Big Hit | Take a 35G hit | - | - | - |
| 12 | `mondays` | <img src="../assets/icons/face-tired.svg" width="28" height="28" alt="" title="face-tired"> | Case of the Mondays | Crash out of a chain of five tricks | - | - | - |
| 13 | `choke` | <img src="../assets/icons/face-sad-cry.svg" width="28" height="28" alt="" title="face-sad-cry"> | Choke | Lead into the final lap and lose the race | - | - | - |
| 14 | `consolation` | <img src="../assets/icons/thumbs-up.svg" width="28" height="28" alt="" title="thumbs-up"> | Consolation Prize | Fastest lap, and off the podium with it | - | - | - |
| 15 | `pile_up` | <img src="../assets/icons/truck-medical.svg" width="28" height="28" alt="" title="truck-medical"> | Pile-Up | Go down with three others | - | - | - |
| 16 | `favorite_spot` | <img src="../assets/icons/campground.svg" width="28" height="28" alt="" title="campground"> | Favorite Spot | Crash three times in a row in one place | - | - | - |
| 17 | `fall_from_grace` | <img src="../assets/icons/arrow-trend-down.svg" width="28" height="28" alt="" title="arrow-trend-down"> | Fall From Grace | Lead at the first split, then finish last | - | - | - |
| 18 | `outclassed` | <img src="../assets/icons/face-flushed.svg" width="28" height="28" alt="" title="face-flushed"> | Outclassed | Finish behind an MX2 bike while on MX1 | - | - | - |

## mxbmrp3 (does not count towards progress)

| # | Id | Icon | Achievement | Bronze | Silver | Gold | Platinum |
|--:|---|---|---|---|---|---|---|
| 1 | `breakout` | <img src="../assets/icons/cubes.svg" width="28" height="28" alt="" title="cubes"> | Brick Breaker | Breakout score 5,000 (@BennyP118) | - | - | - |
| 2 | `tyre_kicker` | <img src="../assets/icons/magnifying-glass.svg" width="28" height="28" alt="" title="magnifying-glass"> | Tyre Kicker | Try each HUD and widget (@BrinkleyPT) | - | - | - |
| 3 | `grand_tour` | <img src="../assets/icons/compass.svg" width="28" height="28" alt="" title="compass"> | Grand Tour | Open every settings tab | - | - | - |
| 4 | `on_air` | <img src="../assets/icons/tower-broadcast.svg" width="28" height="28" alt="" title="tower-broadcast"> | On Air | Connect the web overlay (@Special Ed) | - | - | - |
| 5 | `second_screen` | <img src="../assets/icons/display.svg" width="28" height="28" alt="" title="display"> | Second Screen | Show the HUD on a second screen | - | - | - |
| 6 | `directors_cut` | <img src="../assets/icons/clapperboard.svg" width="28" height="28" alt="" title="clapperboard"> | Director's Cut | Watch 500 director cuts (@Tallon214) | - | - | - |
| 7 | `backseat` | <img src="../assets/icons/headset.svg" width="28" height="28" alt="" title="headset"> | Backseat Driver | Hear 500 spotter calls (@Foreign) | - | - | - |
| 8 | `good_vibrations` | <img src="../assets/icons/wave-square.svg" width="28" height="28" alt="" title="wave-square"> | Good Vibrations | Turn rumble on (@Debra) | - | - | - |
| 9 | `keymaster` | <img src="../assets/icons/keyboard.svg" width="28" height="28" alt="" title="keyboard"> | Keymaster | Bind a hotkey (@Vegi) | - | - | - |
| 10 | `profile_hopper` | <img src="../assets/icons/shuffle.svg" width="28" height="28" alt="" title="shuffle"> | Profile Hopper | Switch profiles 100 times | - | - | - |
| 11 | `fresh_coat` | <img src="../assets/icons/download.svg" width="28" height="28" alt="" title="download"> | Fresh Coat | Install an update in-game | - | - | - |
| 12 | `split_decision` | <img src="../assets/icons/scissors.svg" width="28" height="28" alt="" title="scissors"> | Split Decision | Time a segment (@ZealousidealWin823) | - | - | - |
| 13 | `armchair` | <img src="../assets/icons/couch.svg" width="28" height="28" alt="" title="couch"> | Armchair Marshal | Spectate or replay for 6h | - | - | - |
| 14 | `stalker` | <img src="../assets/icons/eye.svg" width="28" height="28" alt="" title="eye"> | Stalker | Track 10 riders (@turkishmonk) | - | - | - |

## Tinkering (does not count towards progress)

| # | Id | Icon | Achievement | Bronze | Silver | Gold | Platinum |
|--:|---|---|---|---|---|---|---|
| 1 | `config_reloads` | <img src="../assets/icons/wrench.svg" width="28" height="28" alt="" title="wrench"> | Tinkerer | Reload the config | - | - | - |
| 2 | `decorator` | <img src="../assets/icons/palette.svg" width="28" height="28" alt="" title="palette"> | Interior Decorator | Override a colour, font or theme | - | - | - |
| 3 | `dress_up` | <img src="../assets/icons/shirt.svg" width="28" height="28" alt="" title="shirt"> | Made It Yours | Install a pack of any type (@bh5o) | - | - | - |
| 4 | `stylist` | <img src="../assets/icons/paintbrush.svg" width="28" height="28" alt="" title="paintbrush"> | Stylist | Style the web overlay with custom.css | - | - | - |
| 5 | `ungrateful` | <img src="../assets/icons/bell-slash.svg" width="28" height="28" alt="" title="bell-slash"> | Ungrateful | Turn achievement toasts off | - | - | - |
| 6 | `factory_fresh` | <img src="../assets/icons/industry.svg" width="28" height="28" alt="" title="industry"> | Factory Fresh | Reset every setting to defaults | - | - | - |

## Hidden (does not count towards progress)

| # | Id | Icon | Achievement | Bronze | Silver | Gold | Platinum |
|--:|---|---|---|---|---|---|---|
| 1 | `fuel_burnt` | <img src="../assets/icons/seedling.svg" width="28" height="28" alt="" title="seedling"> | Carbon Footprint | Burn 100L of fuel | - | - | - |
| 2 | `prerelease` | <img src="../assets/icons/code-branch.svg" width="28" height="28" alt="" title="code-branch"> | Early Access | Switch to the pre-release channel (@Husk) | - | - | - |
| 3 | `frame_perfect` | <img src="../assets/icons/gauge-high.svg" width="28" height="28" alt="" title="gauge-high"> | Frame Perfect | Hit 480FPS (@Mave) | - | - | - |
| 4 | `phoenix` | <img src="../assets/icons/fire-flame-curved.svg" width="28" height="28" alt="" title="fire-flame-curved"> | Phoenix | Come back after a crash to desktop | - | - | - |
| 5 | `test_pilot` | <img src="../assets/icons/paper-plane.svg" width="28" height="28" alt="" title="paper-plane"> | Test Pilot | Turn on an experimental setting | - | - | - |
| 6 | `under_hood` | <img src="../assets/icons/file-pen.svg" width="28" height="28" alt="" title="file-pen"> | Under the Hood | Edit the settings file by hand | - | - | - |
| 7 | `backup_plan` | <img src="../assets/icons/floppy-disk.svg" width="28" height="28" alt="" title="floppy-disk"> | Backup Plan | Edit the stats file by hand | - | - | - |
| 8 | `homebrew` | <img src="../assets/icons/beer-mug-empty.svg" width="28" height="28" alt="" title="beer-mug-empty"> | Homebrew | Run a build you made yourself | - | - | - |
| 9 | `developer` | <img src="../assets/icons/code.svg" width="28" height="28" alt="" title="code"> | Developer | Enable developer mode | - | - | - |
| 10 | `night_owl` | <img src="../assets/icons/moon.svg" width="28" height="28" alt="" title="moon"> | Night Owl | Ride between two and five in the morning | - | - | - |
| 11 | `anniversary` | <img src="../assets/icons/cake-candles.svg" width="28" height="28" alt="" title="cake-candles"> | Anniversary | Ride on the anniversary of your first run | - | - | - |
| 12 | `palindrome` | <img src="../assets/icons/arrows-left-right.svg" width="28" height="28" alt="" title="arrows-left-right"> | Palindrome | Set a lap time the same backwards | - | - | - |
| 13 | `deja_vu` | <img src="../assets/icons/clone.svg" width="28" height="28" alt="" title="clone"> | Deja Vu | Set two identical lap times in a session | - | - | - |
| 14 | `solo_race` | <img src="../assets/icons/heart-crack.svg" width="28" height="28" alt="" title="heart-crack"> | Just Me Then | Finish a race nobody else started | - | - | - |
| 15 | `peace_out` | <img src="../assets/icons/hand-peace.svg" width="28" height="28" alt="" title="hand-peace"> | Peace Out | Ride through three riders down | - | - | - |
| 16 | `digging` | <img src="../assets/icons/person-digging.svg" width="28" height="28" alt="" title="person-digging"> | Digging a Hole | Spin the rear wheel in place for 10s | - | - | - |
| 17 | `ghost_ride` | <img src="../assets/icons/ghost.svg" width="28" height="28" alt="" title="ghost"> | Ghost Ride | Let the bike ride alone for 3.0s | - | - | - |
| 18 | `grounded` | <img src="../assets/icons/arrows-down-to-line.svg" width="28" height="28" alt="" title="arrows-down-to-line"> | Grounded | A clean lap without leaving the ground | - | - | - |
| 19 | `flat_out` | <img src="../assets/icons/gauge.svg" width="28" height="28" alt="" title="gauge"> | Flat Out | A clean lap without touching the brakes | - | - | - |
| 20 | `photocopy` | <img src="../assets/icons/copy.svg" width="28" height="28" alt="" title="copy"> | Photocopy | Your best lap equals a rival's, to the ms | - | - | - |

128 achievements, 290 tiers.
