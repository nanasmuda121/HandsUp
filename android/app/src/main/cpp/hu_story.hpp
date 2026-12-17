#pragma once
#include "hu_math.hpp"
#include "hu_world.hpp"
#include <string>
#include <vector>
#include <algorithm>

namespace hu {

enum class WeaponId : int {
    FISTS = 0,
    KNIFE = 1,
    PISTOL = 2,
    REVOLVER = 3,
    UZI = 4,
    SMG = 5,
    SHOTGUN = 6,
    CARBINE = 7,
    COUNT
};

struct WeaponSpec {
    WeaponId id;
    const char* name;
    const char* modelId;
    float damage;
    float range;
    float cooldown;
    int maxAmmo;
    bool isMelee;
    const char* soundId;
    float spread;
    int pellets;
    float recoil;
    float knockback;
    float gripZ;
};

inline const WeaponSpec kWeapons[int(WeaponId::COUNT)] = {
    {WeaponId::FISTS,    "Fists",           "",            24.0f, 2.2f,  0.40f, 0,   true,  "punch",    0.00f, 1, 0.000f, 0.45f, 0.00f},
    {WeaponId::KNIFE,    "Street Blade",    "wpn_knife",   48.0f, 2.6f,  0.36f, 0,   true,  "punch",    0.00f, 1, 0.000f, 0.55f, 0.00f},
    {WeaponId::PISTOL,   "9mm Pistol",      "wpn_pistol",  34.0f, 45.0f, 0.28f, 120, false, "pistol",   0.016f,1, 0.018f, 0.35f, 0.14f},
    {WeaponId::REVOLVER, ".357 Revolver",   "wpn_revolver",62.0f, 52.0f, 0.52f, 60,  false, "revolver", 0.008f,1, 0.036f, 0.78f, 0.16f},
    {WeaponId::UZI,      "MAC-10 Uzi",      "wpn_uzi",     22.0f, 38.0f, 0.10f, 240, false, "smg",      0.048f,1, 0.013f, 0.20f,-0.02f},
    {WeaponId::SMG,      "Tactical MP5",    "wpn_smg",     26.0f, 48.0f, 0.095f,240, false, "smg",      0.028f,1, 0.012f, 0.25f, 0.05f},
    {WeaponId::SHOTGUN,  "Pump Shotgun",    "wpn_shotgun", 19.0f, 22.0f, 0.76f, 48,  false, "shotgun",  0.095f,6, 0.058f, 1.35f, 0.28f},
    {WeaponId::CARBINE,  "Assault Carbine", "wpn_carbine", 36.0f, 65.0f, 0.12f, 210, false, "carbine",  0.022f,1, 0.016f, 0.38f, 0.26f},
};

enum class EndingId : int {
    NONE = 0,
    THE_KING = 1,
    BROTHERS = 2,
    BEHIND_BARS = 3,
    NO_MERCY = 4,
};

struct DialogueLine {
    std::string speaker;
    std::string speakerModelId;
    std::string text;
    std::string animClip;
};

struct MissionDef {
    int id = 0;
    int chapter = 1;
    const char* chapterTitle = "";
    const char* title = "";
    const char* objectiveText = "";
    Vec3 targetPos{};
    int targetKills = 0;
    bool requireEscapeWanted = false;
    bool requireReachZone = false;
    bool isFinalChoice = false;
    int rewardCash = 0;
    int rewardRespect = 0;
    int minWanted = 0;
};

struct RadioMsg {
    std::string text;
    float timer = 0.0f;
};

class GameStoryState {
public:
    // Player progression
    int cash = 1200;
    int respect = 15;
    int tatangBond = 65;   // 0..100: shapes BROTHERS vs THE KING / NO MERCY!
    int corruption = 0;    // 0..100: bribes & dirty deals with Wallace/Salazar
    int gangRecruits = 2;  // recruited Los O'conners followers
    int chapter = 1;       // 1..6
    int missionIdx = 0;    // 0..11 (2 missions per chapter!)
    bool missionActive = false;
    bool missionDone = false;
    bool allMissionsFinished = false;
    EndingId activeEnding = EndingId::NONE;

    // Territory reputation per 5 districts (0..100)
    int turfRep[5]{65, 25, 35, 10, 15};

    // 8 Police Systems state
    int wantedStars = 0;        // 0..6 stars
    float heatTimer = 0.0f;     // seconds remaining before heat cools if out of sight
    float evidenceMeter = 8.0f; // 0..100% Detective Morrison's investigation case!
    bool morrisonDeployed = false;
    bool arrestPromptActive = false;
    float arrestTimer = 0.0f;
    bool playerSurrendered = false;
    int bribeCooldown = 0;
    std::string newsHeadline = "SAN VEYRA CHANNEL 4: Street gangs clash in El Barrio; Police launch priority review.";
    std::vector<RadioMsg> radioFeed;
    float radioPollTimer = 0.0f;

    // Cutscene / Dialogue state
    bool inCutscene = false;
    std::vector<DialogueLine> cutsceneLines;
    size_t cutsceneCursor = 0;
    bool awaitingFinalChoice = false;

    // Active mission tracking
    int missionKills = 0;
    bool missionZoneReached = false;
    bool unlockedWeapons[int(WeaponId::COUNT)]{true, true, true, false, false, false, false, false};
    int ammo[int(WeaponId::COUNT)]{0, 0, 72, 0, 0, 0, 0, 0};
    WeaponId currentWeapon = WeaponId::PISTOL;

    std::vector<MissionDef> missions;

    void Init(const SanVeyraWorld& world) {
        missions.clear();
        missions.push_back({0, 1, "Chapter 1 - Welcome to Hell", "Born Criminal",
            "Temui Lil Tatang lalu serang pos Eastside Syndicate di distrik Timur.",
            world.EastsideTurfPos(), 4, false, true, false, 1500, 15, 0});
        missions.push_back({1, 1, "Chapter 1 - Welcome to Hell", "First Major Score",
            "Rampok gudang suplai Salazar di Dock & kabur dari kejaran polisi!",
            world.WarehouseScorePos(), 4, true, true, false, 2400, 20, 2});

        missions.push_back({2, 2, "Chapter 2 - Wanted Man", "Silence the Snitch",
            "Selamatkan anggota Los O'conners di dekat markas polisi sebelum diinterogasi Morrison.",
            world.PoliceHQPos(), 4, true, true, false, 3000, 25, 2});
        missions.push_back({3, 2, "Chapter 2 - Wanted Man", "Boulevard Stakeout",
            "Hadapi penyergapan SUV Detektif Morrison di pusat kota & lolos dari 3 bintang!",
            world.CityHallPos(), 5, true, true, false, 3800, 30, 3});

        missions.push_back({4, 3, "Chapter 3 - Dirty Badges", "Dock 4 Conspiracy",
            "Rebut bukti transaksi polisi korup & anak buah Victor Salazar di Dermaga 4.",
            world.Dock4Pos(), 6, false, true, false, 4800, 35, 2});
        missions.push_back({5, 3, "Chapter 3 - Dirty Badges", "Commissioner's Shadow",
            "Tekan kaki tangan Komisaris Wallace di Balai Kota (buka jaringan suap!).",
            world.CityHallPos(), 5, true, true, false, 5500, 40, 3});

        missions.push_back({6, 4, "Chapter 4 - Public Enemy", "No Safe Block",
            "Pertahankan Markas Los O'conners dari serangan gabungan Geng Rival & Polisi Taktis!",
            world.HideoutPos(), 7, false, true, false, 6500, 45, 3});
        missions.push_back({7, 4, "Chapter 4 - Public Enemy", "Morrison's Trap",
            "Bongkar jebakan Detektif Morrison di Downtown dan tahan gempuran 4 bintang!",
            world.CityHallPos(), 6, true, true, false, 7800, 50, 4});

        missions.push_back({8, 5, "Chapter 5 - The Betrayal", "Blood Money",
            "Victor Salazar menjebakmu! Terobos kepungan SWAT & rival di Pabrik Tua.",
            world.FactoryBetrayalPos(), 8, false, true, false, 9500, 60, 4});
        missions.push_back({9, 5, "Chapter 5 - The Betrayal", "Tatang's Secret",
            "Temui Tatang di Markas: rahasia pengkhianatan Victor & Wallace terungkap!",
            world.HideoutPos(), 0, false, true, false, 5000, 40, 0});

        missions.push_back({10, 6, "Chapter 6 - Hands Up", "Siege of Salazar Heights",
            "Serbu kediaman Victor Salazar! Habisi pengawalnya & hadapi SWAT!",
            world.SalazarEstatePos(), 8, false, true, false, 15000, 80, 5});
        missions.push_back({11, 6, "Chapter 6 - Hands Up", "No One Is Untouchable",
            "Pertemuan terakhir: Pablo, Tatang, Victor, dan Detektif Morrison!",
            world.SalazarEstatePos(), 4, false, true, true, 25000, 100, 6});

        PushRadio("DISPATCH: All San Veyra units, maintain patrol in El Barrio. Eyes on Los O'conners.");
        UpdateNews();
    }

    const MissionDef* CurrentMission() const {
        if (missionIdx < 0 || missionIdx >= int(missions.size())) return nullptr;
        return &missions[missionIdx];
    }

    void PushRadio(const std::string& msg) {
        if (radioFeed.size() > 5) radioFeed.erase(radioFeed.begin());
        radioFeed.push_back({msg, 8.5f});
    }

    void AddCrimeHeat(int starsBump, float evidenceBump, const char* radioText) {
        int prev = wantedStars;
        wantedStars = std::min(6, std::max(wantedStars, starsBump));
        if (starsBump == 1 && prev >= 1 && heatTimer < 12.0f) {
            // Repeated crimes while already wanted escalate stars!
            if (evidenceBump >= 8.0f && prev < 6) wantedStars = std::min(6, prev + 1);
        }
        heatTimer = 18.0f + wantedStars * 6.0f;
        evidenceMeter = ClampF(evidenceMeter + evidenceBump, 0.0f, 100.0f);
        morrisonDeployed = (wantedStars >= 4 || evidenceMeter >= 55.0f);
        if (wantedStars > prev && radioText) {
            PushRadio(radioText);
        }
        UpdateNews();
    }

    void UpdateNews() {
        if (activeEnding == EndingId::THE_KING) {
            newsHeadline = "BREAKING NEWS: Criminal kingpin Pablo O'conner tightens iron grip over San Veyra.";
        } else if (activeEnding == EndingId::BROTHERS) {
            newsHeadline = "SAN VEYRA CHANNEL 4: Los O'conners leadership vanishes; gang violence cools overnight.";
        } else if (activeEnding == EndingId::BEHIND_BARS) {
            newsHeadline = "BREAKING NEWS: Detective Richard Morrison arrests wanted kingpin Pablo O'conner!";
        } else if (activeEnding == EndingId::NO_MERCY) {
            newsHeadline = "EMERGENCY ALERT: Los O'conners splinters; San Veyra plunges into citywide chaos!";
        } else if (wantedStars >= 5) {
            newsHeadline = "LIVE CHOPPER CAM: SWAT & Federal Units surround Pablo O'conner! Stay indoors!";
        } else if (wantedStars >= 3) {
            newsHeadline = "CHANNEL 4 ALERT: Detective Morrison leads manhunt for Los O'conners leader Pablo O'conner.";
        } else if (chapter >= 4) {
            newsHeadline = "INVESTIGATION SPECIAL: Who protects San Veyra's syndicates? Public Enemy #1 Pablo O'conner.";
        } else if (chapter == 3) {
            newsHeadline = "CHANNEL 4: Rumors of corrupt badges rock San Veyra PD under Commissioner Wallace.";
        } else if (chapter == 2) {
            newsHeadline = "CRIME WATCH: Detective Richard Morrison forms special task force targeting Los O'conners.";
        } else {
            newsHeadline = "SAN VEYRA 2004: Turf tensions rise as Los O'conners expand out of El Barrio.";
        }
    }

    void StartPrologueCutscene() {
        inCutscene = true;
        cutsceneCursor = 0;
        cutsceneLines = {
            {"Pablo O'conner", "pablo",
             "Di kota ini, orang yang punya uang membeli hukum. Orang yang punya kekuasaan membuat hukum.", "fold_arms"},
            {"Lil Tatang", "tatang",
             "Bro, polisi mulai pasang mata di El Barrio. Detektif baru itu, Morrison, bukan polisi receh.", "talk"},
            {"Pablo O'conner", "pablo",
             "Biarkan mereka menonton. Kita ambil alih Eastside malam ini. Siapkan mesinnya, Tang.", "talk_2"},
        };
    }

    void StartMission(int idx) {
        if (idx < 0 || idx >= int(missions.size())) return;
        missionIdx = idx;
        missionActive = true;
        missionDone = false;
        missionKills = 0;
        missionZoneReached = false;
        const MissionDef& m = missions[idx];
        chapter = m.chapter;
        if (m.minWanted > wantedStars) wantedStars = m.minWanted;
        if (m.minWanted > 0) heatTimer = 25.0f;

        // Unlock progressive street arsenal cleanly along the story
        if (idx >= 1) { unlockedWeapons[int(WeaponId::UZI)] = true; ammo[int(WeaponId::UZI)] += 90; }
        if (idx >= 3) { unlockedWeapons[int(WeaponId::SHOTGUN)] = true; ammo[int(WeaponId::SHOTGUN)] += 24; }
        if (idx >= 5) { unlockedWeapons[int(WeaponId::REVOLVER)] = true; ammo[int(WeaponId::REVOLVER)] += 36; }
        if (idx >= 7) { unlockedWeapons[int(WeaponId::SMG)] = true; ammo[int(WeaponId::SMG)] += 120; }
        if (idx >= 9) { unlockedWeapons[int(WeaponId::CARBINE)] = true; ammo[int(WeaponId::CARBINE)] += 120; }

        inCutscene = true;
        cutsceneCursor = 0;
        cutsceneLines.clear();
        if (idx == 0) {
            StartPrologueCutscene();
        } else if (idx == 2) {
            cutsceneLines = {
                {"Detective Morrison", "morrison",
                 "Nama Pablo O'conner muncul di tiga TKP berbeda minggu ini. Aku akan menjatuhkannya sendiri.", "fold_arms"},
                {"Commissioner Wallace", "wallace",
                 "Hati-hati, Morrison. Jangan menyentuh jalur pelabuhan tanpa izin dariku.", "talk"},
            };
        } else if (idx == 4) {
            cutsceneLines = {
                {"Lil Tatang", "tatang",
                 "Pablo! Lencana kotor PD ternyata setor ke Victor Salazar di Dermaga 4!", "shout"},
                {"Pablo O'conner", "pablo",
                 "Jadi bukan cuma polisi yang memburu kita... tapi permainan politik kotor mereka. Ambil buktinya.", "talk"},
            };
        } else if (idx == 6) {
            cutsceneLines = {
                {"Lil Tatang", "tatang",
                 "Wajahmu di setiap TV San Veyra sekarang, Pab. Apa kita masih bisa keluar dari hidup ini?", "no"},
                {"Pablo O'conner", "pablo",
                 "Sudah terlambat untuk mundur, Tang. Pegang senjatamu — mereka datang ke blok kita!", "pistol_idle"},
            };
        } else if (idx == 8) {
            cutsceneLines = {
                {"Victor Salazar", "salazar",
                 "Terima kasih sudah membersihkan jalanan untukku, Pablo. Sayangnya, Morrison & SWAT sudah di depan pintu.", "talk"},
                {"Pablo O'conner", "pablo",
                 "Salazar pengkhianat! Kita tembus kepungan ini sekarang!", "shout"},
            };
        } else if (idx == 9) {
            cutsceneLines = {
                {"Lil Tatang", "tatang",
                 "Aku dapat file rahasia Wallace. Jika kita bertahan malam ini... kita harus pilih hidup macam apa yang kita mau.", "talk"},
                {"Pablo O'conner", "pablo",
                 "Satu urusan lagi: Salazar dan Morrison. Setelah itu, San Veyra tahu siapa kita.", "fold_arms"},
            };
        } else if (idx == 11) {
            cutsceneLines = {
                {"Detective Morrison", "morrison",
                 "Berakhir di sini, O'conner! Helikopter di atas, SWAT di bawah! HANDS UP!", "police_arrest"},
                {"Pablo O'conner", "pablo",
                 "Kita lihat siapa yang lebih dulu berkedip, Detektif.", "pistol_idle"},
            };
        } else {
            cutsceneLines = {
                {"Pablo O'conner", "pablo", m.objectiveText, "talk"},
            };
        }
        UpdateNews();
    }

    void AdvanceCutscene() {
        if (!inCutscene) return;
        cutsceneCursor++;
        if (cutsceneCursor >= cutsceneLines.size()) {
            inCutscene = false;
        }
    }

    bool CheckMissionCompletion(const Vec3& playerPos) {
        if (!missionActive || missionDone || inCutscene || awaitingFinalChoice) return false;
        const MissionDef* m = CurrentMission();
        if (!m) return false;

        float dist = Vec2{playerPos.x - m->targetPos.x, playerPos.z - m->targetPos.z}.Len();
        if (!missionZoneReached && dist < 18.0f) {
            missionZoneReached = true;
            PushRadio("MISSION: Target zone reached! Eliminate hostile forces.");
        }
        bool reachOk = !m->requireReachZone || missionZoneReached;
        bool killOk = (missionKills >= m->targetKills);
        bool escapeOk = !m->requireEscapeWanted || (wantedStars == 0);
        if (reachOk && killOk && escapeOk) {
            if (m->isFinalChoice) {
                awaitingFinalChoice = true;
                return false;
            }
            CompleteCurrentMission();
            return true;
        }
        return false;
    }

    void CompleteCurrentMission() {
        const MissionDef* m = CurrentMission();
        if (!m) return;
        cash += m->rewardCash;
        respect += m->rewardRespect;
        int d = int(DistrictId::EL_BARRIO);
        if (m->id == 0) d = int(DistrictId::EASTSIDE);
        else if (m->id == 1 || m->id == 4 || m->id == 8) d = int(DistrictId::INDUSTRIAL);
        else if (m->id == 3 || m->id == 5 || m->id == 7) d = int(DistrictId::DOWNTOWN);
        else if (m->id >= 10) d = int(DistrictId::SALAZAR_HILL);
        turfRep[d] = std::min(100, turfRep[d] + 25);

        missionActive = false;
        missionDone = true;
        if (missionIdx + 1 < int(missions.size())) {
            missionIdx++;
            chapter = missions[missionIdx].chapter;
        } else {
            allMissionsFinished = true;
        }
        UpdateNews();
    }

    void TriggerEnding(EndingId ending) {
        activeEnding = ending;
        awaitingFinalChoice = false;
        missionActive = false;
        missionDone = true;
        allMissionsFinished = true;
        wantedStars = 0;
        if (ending == EndingId::BEHIND_BARS) {
            playerSurrendered = true;
        }
        UpdateNews();
    }

    bool TryBribeCorruptPolice() {
        int cost = 400 + wantedStars * 350;
        if (wantedStars <= 0 || cash < cost) return false;
        cash -= cost;
        corruption = std::min(100, corruption + 15);
        wantedStars = 0;
        heatTimer = 0.0f;
        evidenceMeter = std::max(0.0f, evidenceMeter - 12.0f);
        PushRadio("CORRUPT DISPATCH: Unit 14 reporting false alarm. Suspect cleared from terminal.");
        UpdateNews();
        return true;
    }

    void Step(float dt, bool playerHiddenFromCops) {
        for (size_t i = 0; i < radioFeed.size();) {
            radioFeed[i].timer -= dt;
            if (radioFeed[i].timer <= 0.0f) radioFeed.erase(radioFeed.begin() + i);
            else ++i;
        }
        if (wantedStars > 0 && playerHiddenFromCops) {
            heatTimer -= dt;
            if (heatTimer <= 0.0f) {
                wantedStars--;
                heatTimer = (wantedStars > 0) ? 10.0f : 0.0f;
                if (wantedStars == 0) {
                    PushRadio("DISPATCH: Visual lost on O'conner. Return to sector patrol.");
                    UpdateNews();
                }
            }
        }
        if (wantedStars >= 2) {
            radioPollTimer += dt;
            if (radioPollTimer > 11.0f) {
                radioPollTimer = 0.0f;
                if (wantedStars >= 5) PushRadio("SWAT COMMAND: Containment perimeter tight! Shoot to incapacitate!");
                else if (wantedStars >= 4) PushRadio("MORRISON: Cut off his escape route! Do NOT let O'conner slip away!");
                else PushRadio("UNIT 22: Suspect spotted! Requesting backup cruisers!");
            }
        }
    }
};

} // namespace hu
