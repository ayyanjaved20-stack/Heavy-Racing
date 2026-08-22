#include <iostream>
#include <SFML/Graphics.hpp>
#include <cmath>
#include <fstream>
#include <cstdio>
#include <algorithm>
#include <cstdlib>
#include <ctime>
#include <string>
#include <vector>
using namespace std;

// every tunable knob lives up here. change numbers, watch chaos
const float HORIZON_Y = 355.f;
const float BOTTOM_Y = 720.f;
const float CENTER_X = 640.f;
const float Z_MIN = 1.f;
const float Z_MAX = 100.f;
const float Z_RANGE = Z_MAX - Z_MIN;
const float ROAD_HALF_W = 510.f;
const float LANE_OFFSET = 170.f;
const float DASH_HALF_W = 7.f;
const float RAIL_CORE_W = 5.f;
const float RAIL_GLOW_W = 16.f;
const sf::Color NEON_MAGENTA(255, 0, 127);
const sf::Color WATER_TOP(40, 27, 94);
const sf::Color WATER_BOTTOM(20, 16, 56);
const sf::Color GRID_LINE(120, 100, 215);
const sf::Color SLATE(38, 38, 51);
const sf::Color CHARCOAL(27, 27, 36);
const int STRIP_COUNT = (int)(Z_RANGE / 1.25f);
const float STRIP_DZ = Z_RANGE / STRIP_COUNT;
const float SEGMENT_DUTY = 0.5f;
const float SCROLL_GAIN = 0.06f;
const float ROAD_FADE_PX = 110.f;
const float SEGMENT_FADE_PX = 80.f;
const float LANE_W = 340.f;
const float NPC_WORLD_W = 110.f;
const int NPC_TARGET = 9;
const float MAX_SPEED = 300.f;
const float MIN_SPEED = 60.f;
const float CRUISE_SPEED = 135.f;
const float ACCEL_RATE = 82.5f;
const float BRAKE_RATE = 133.f;
const float COAST_RATE = 40.f;
const float STEER_SPEED = 400.f;

// pseudo-3d core: everything scales by 1/z. closer = bigger. thats the whole trick
static float projectY(float z)
{
    return HORIZON_Y + (BOTTOM_Y - HORIZON_Y) * (Z_MIN / z);
}

static float projectHalfW(float z)
{
    return ROAD_HALF_W * (Z_MIN / z);
}

static float projectX(float worldX, float z)
{
    return CENTER_X + worldX * (Z_MIN / z);
}

enum class GameState
{
    Menu,
    Playing,
    GameOver
};

// scans up from the bottom for the first row with visible pixels = tire contact line,
// so sprites sit ON the road instead of floating on transparent padding
static float computeBaseFrac(const sf::Texture &tex)
{
    sf::Image img = tex.copyToImage();
    unsigned int iw = img.getSize().x;
    unsigned int ih = img.getSize().y;

    for (int row = (int)ih - 1; row >= 0; row--)
    {
        for (unsigned int x = 0; x < iw; x++)
        {
            if (img.getPixel(sf::Vector2u(x, (unsigned)row)).a > 10)
            {
                return (float)(row + 1) / (float)ih;
            }
        }
    }

    return 1.f;
}

static string pad6(int v)
{
    char buf[16];
    snprintf(buf, sizeof(buf), "%06d", v);
    return buf;
}

class Highscore
{
public:
    Highscore()
    {
        ifstream in("highscore.txt");

        if (in >> value_)
        {
        }
    }

    int value() const
    {
        return value_;
    }

    void submit(int score)
    {
        if (score > value_)
        {
            value_ = score;
            ofstream out("highscore.txt");
            out << value_;
        }
    }

private:
    int value_ = 0;
};

// smoke puffs are static: they spawn, sit there, fade out. no wind sim lol
class SmokeSystem
{
public:
    struct Puff
    {
        sf::Vector2f pos;
        float life;
        float maxLife;
        float size;
    };

    void clear()
    {
        puffs_.clear();
        timer_ = 0.f;
    }

    // pairs from both rear tires while ur fast enough, gated by a lil timer
    void tryEmit(float deltaTime, bool allowed, const sf::Vector2f &carPos,
                 float carW, float carH)
    {
        if (!allowed)
        {
            timer_ = 0.f;
            return;
        }

        timer_ -= deltaTime;

        while (timer_ <= 0.f)
        {
            timer_ += 0.045f;

            for (int side = -1; side <= 1; side += 2)
            {
                Puff p;
                p.pos = {carPos.x + side * carW * 0.38f,
                         carPos.y - carH * 0.10f};
                p.maxLife = 0.55f;
                p.life = p.maxLife;
                p.size = carW * 0.42f;

                puffs_.push_back(p);
            }
        }
    }

    void advance(float deltaTime)
    {
        for (auto &sm : puffs_)
        {
            sm.life -= deltaTime;
        }

        for (int i = (int)puffs_.size() - 1; i >= 0; i--)
        {
            if (puffs_[i].life <= 0.f)
            {
                puffs_.erase(puffs_.begin() + i);
            }
        }
    }

    void draw(sf::RenderWindow &window, const sf::Texture &smokeTex) const
    {
        if (smokeTex.getSize().x == 0)
        {
            return;
        }

        for (const auto &sm : puffs_)
        {
            sf::Sprite puff(smokeTex);
            float lr = sm.life / sm.maxLife;
            float sc = sm.size / smokeTex.getSize().x;
            puff.setOrigin({smokeTex.getSize().x / 2.f,
                            smokeTex.getSize().y / 2.f});
            puff.setScale({sc, sc});
            puff.setPosition(sm.pos);
            puff.setColor(sf::Color(225, 223, 232,
                                    static_cast<uint8_t>(lr * 150.f)));
            window.draw(puff);
        }
    }

private:
    vector<Puff> puffs_;
    float timer_ = 0.f;
};

class PlayerCar
{
public:
    explicit PlayerCar(const sf::Texture &tex)
        : sprite_(tex),
          width_((float)tex.getSize().x),
          height_((float)tex.getSize().y),
          baseFrac_(computeBaseFrac(tex))
    {
        // pivot at bottom-center so drift rotates around the tire line, not mid-air
        sprite_.setOrigin({width_ / 2.f, height_ * baseFrac_});
        reset();
    }

    void reset()
    {
        driftRot_ = 0.f;
        sprite_.setRotation(sf::degrees(0.f));
        sprite_.setPosition({CENTER_X, 570.f + height_ * baseFrac_});
    }

    void steer(float deltaTime, int dir)
    {
        sprite_.move({dir * STEER_SPEED * deltaTime, 0.f});
    }

    // brake + steer = rear kicks out a lil, eased so it reads smooth
    void applyDrift(float deltaTime, float targetDeg)
    {
        driftRot_ += (targetDeg - driftRot_) * min(1.f, deltaTime * 9.f);
        sprite_.setRotation(sf::degrees(driftRot_));
    }

    void clampX(float roadLeft, float roadRight)
    {
        sf::Vector2f p = sprite_.getPosition();

        if (p.x - width_ / 2.f < roadLeft)
        {
            sprite_.setPosition({roadLeft + width_ / 2.f, p.y});
        }

        if (p.x + width_ / 2.f > roadRight)
        {
            sprite_.setPosition({roadRight - width_ / 2.f, p.y});
        }
    }

    // shadow glued to the wheel line so the car feels planted, not hover-car
    void drawShadow(sf::RenderWindow &window) const
    {
        float shR = width_ * 0.75f;
        float wheelY = sprite_.getPosition().y;

        sf::CircleShape carShadow(shR);
        carShadow.setScale({1.f, 0.22f});
        carShadow.setFillColor(sf::Color(0, 0, 0, 145));
        carShadow.setOrigin({shR, shR});
        carShadow.setPosition({sprite_.getPosition().x, wheelY});
        window.draw(carShadow);

        float wOff = width_ * 0.30f;
        float wr = width_ * 0.17f;

        for (int ws = 0; ws < 2; ws++)
        {
            sf::CircleShape contact(wr);
            contact.setScale({1.f, 0.5f});
            contact.setFillColor(sf::Color(0, 0, 0, 205));
            contact.setOrigin({wr, wr});
            contact.setPosition({sprite_.getPosition().x +
                                     (ws == 0 ? -wOff : wOff),
                                 wheelY});
            window.draw(contact);
        }
    }

    void draw(sf::RenderWindow &window) const
    {
        window.draw(sprite_);
    }

    sf::Vector2f position() const
    {
        return sprite_.getPosition();
    }

    float width() const { return width_; }
    float height() const { return height_; }
    float baseFrac() const { return baseFrac_; }

private:
    sf::Sprite sprite_;
    float width_;
    float height_;
    float baseFrac_;
    float driftRot_ = 0.f;
};

class TrafficManager
{
public:
    struct NpcCar
    {
        int texIndex;
        bool special;
        float z;
        float laneX;
        float speed;
        bool dead;
    };

    explicit TrafficManager(const sf::Texture &fallbackTex)
        : fallbackTex_(&fallbackTex)
    {
        for (int i = 1; i <= 4; i++)
        {
            sf::Texture t;

            if (t.loadFromFile("assets/npc car " + std::to_string(i) + ".png"))
            {
                textures_.push_back(std::move(t));
            }
        }

        hasSpecial_ = specialTex_.loadFromFile("assets/special car.png");

        for (const auto &t : textures_)
        {
            baseFracs_.push_back(computeBaseFrac(t));
        }

        specialBaseFrac_ = hasSpecial_ ? computeBaseFrac(specialTex_) : 1.f;
    }

    // roll random lane/z/speed, skip if it would stack on someone. 8 tries then give up
    bool trySpawn()
    {
        for (int attempt = 0; attempt < 8; attempt++)
        {
            NpcCar c{};
            c.special = hasSpecial_ && (rand() % 100) < 8;
            c.texIndex = textures_.empty() ? -1 : rand() % (int)textures_.size();
            c.laneX = ((rand() % 3) - 1) * LANE_W;
            c.z = Z_MAX * 0.6f + (rand() % 1000) / 1000.f * (Z_MAX * 0.4f);
            c.speed = c.special ? (float)(240 + rand() % 51) : (float)(90 + rand() % 151);
            c.dead = false;

            bool blocked = false;

            for (const auto &o : npcs_)
            {
                if (o.laneX == c.laneX && fabs(o.z - c.z) < 6.f)
                {
                    blocked = true;
                    break;
                }
            }

            if (!blocked)
            {
                npcs_.push_back(c);
                return true;
            }
        }

        return false;
    }

    void fillToTarget(int target)
    {
        int guard = 0;

        while ((int)npcs_.size() < target && guard++ < 200)
        {
            trySpawn();
        }
    }

    void clear()
    {
        npcs_.clear();
    }

    size_t count() const
    {
        return npcs_.size();
    }

    void update(float deltaTime, float playerSpeed)
    {
        for (auto &n : npcs_)
        {
            // match speed with whoever ur creeping up on in-lane, npcs dont rear-end each other
            for (auto &o : npcs_)
            {
                if (&o == &n || o.laneX != n.laneX || o.z <= n.z)
                {
                    continue;
                }

                if (o.z - n.z < 5.f && n.speed > o.speed)
                {
                    n.speed = o.speed;
                }
            }

            // relative motion: faster than u = pulls away, slower = comes at u
            n.z -= (playerSpeed - n.speed) * SCROLL_GAIN * deltaTime;

            if (n.z < 0.8f || n.z > Z_MAX + 8.f)
            {
                n.dead = true;
            }
        }

        for (int i = (int)npcs_.size() - 1; i >= 0; i--)
        {
            if (npcs_[i].dead)
            {
                npcs_.erase(npcs_.begin() + i);
            }
        }
    }

    // forgiving aabb: shrink both boxes 15% so near misses dont end the run
    bool checkHit(float pLeft, float pRight, float pTop, float pBottom,
                  float playerW, float playerH) const
    {
        for (const auto &n : npcs_)
        {
            const sf::Texture *ntex;

            if (n.special && hasSpecial_)
            {
                ntex = &specialTex_;
            }
            else if (n.texIndex >= 0)
            {
                ntex = &textures_[n.texIndex];
            }
            else
            {
                ntex = fallbackTex_;
            }

            float s = Z_MIN / n.z;
            float nw = NPC_WORLD_W * s;
            float nh = nw * ntex->getSize().y / ntex->getSize().x;
            float nCx = CENTER_X + n.laneX * s;
            float nBottom = projectY(n.z);

            float nl = nCx - nw * 0.425f;
            float nr = nCx + nw * 0.425f;
            float ntp = nBottom - nh * 0.925f;

            bool xOverlap = nr > pLeft + playerW * 0.15f && nl < pRight - playerW * 0.15f;
            bool yOverlap = nBottom > pTop + playerH * 0.15f && ntp < pBottom - playerH * 0.15f;

            if (xOverlap && yOverlap)
            {
                return true;
            }
        }

        return false;
    }

    // far to near so overlapping cars layer correctly
    void draw(sf::RenderWindow &window) const
    {
        struct DrawItem
        {
            float z;
            int index;
        };

        vector<DrawItem> drawOrder;

        for (int i = 0; i < (int)npcs_.size(); i++)
        {
            if (npcs_[i].z >= 0.8f)
            {
                drawOrder.push_back({npcs_[i].z, i});
            }
        }

        for (size_t a = 0; a + 1 < drawOrder.size(); a++)
        {
            for (size_t b = a + 1; b < drawOrder.size(); b++)
            {
                if (drawOrder[b].z > drawOrder[a].z)
                {
                    DrawItem tmp = drawOrder[a];
                    drawOrder[a] = drawOrder[b];
                    drawOrder[b] = tmp;
                }
            }
        }

        for (const auto &d : drawOrder)
        {
            const NpcCar &n = npcs_[d.index];

            const sf::Texture *tex;
            float baseFrac;

            if (n.special && hasSpecial_)
            {
                tex = &specialTex_;
                baseFrac = specialBaseFrac_;
            }
            else if (n.texIndex >= 0)
            {
                tex = &textures_[n.texIndex];
                baseFrac = baseFracs_[n.texIndex];
            }
            else
            {
                tex = fallbackTex_;
                baseFrac = 1.f;
            }

            float s = Z_MIN / n.z;
            float w = NPC_WORLD_W * s;
            float h = w * tex->getSize().y / tex->getSize().x;
            float cx = CENTER_X + n.laneX * s;
            float byBottom = projectY(n.z);

            float fadeA = (byBottom - HORIZON_Y) / SEGMENT_FADE_PX;

            if (fadeA > 1.f)
            {
                fadeA = 1.f;
            }

            if (fadeA < 0.f)
            {
                fadeA = 0.f;
            }

            sf::Sprite car(*tex);
            car.setScale({w / tex->getSize().x, h / tex->getSize().y});
            car.setOrigin({tex->getSize().x / 2.f, tex->getSize().y * baseFrac});
            car.setPosition({cx, byBottom});
            car.setColor(sf::Color(255, 255, 255, static_cast<uint8_t>(fadeA * 255.f)));
            window.draw(car);
        }
    }

private:
    const sf::Texture *fallbackTex_;
    vector<sf::Texture> textures_;
    sf::Texture specialTex_;
    bool hasSpecial_ = false;
    vector<float> baseFracs_;
    float specialBaseFrac_ = 1.f;
    vector<NpcCar> npcs_;
};

class World
{
public:
    explicit World(const sf::Texture &backTex)
        : backsp_(backTex)
    {
        unsigned int bw = backTex.getSize().x;
        unsigned int bh = backTex.getSize().y;
        // oversized on purpose: covers the speed-zoom envelope, no black bars ever
        backsp_.setScale({(1280.0f + 220.0f) / bw, (720.0f + 120.0f) / bh});

        hasBuildings_ = buildingsTex_.loadFromFile("assets/buildings.png");
        hasPalms_ = palmsTex_.loadFromFile("assets/palms.png");

        buildSilhouettes();

        hasSun_ = sunTex_.loadFromFile("assets/sun.png");

        if (hasSun_)
        {
            float sunScale = 1280.f / sunTex_.getSize().x;
            sunSprite_.setScale({sunScale, sunScale});
            sunSprite_.setOrigin({sunTex_.getSize().x / 2.f, sunTex_.getSize().y / 2.f});
            sunSprite_.setPosition({CENTER_X, HORIZON_Y});
        }

        buildWaterGradient();
        buildBrickTexture();
    }

    // the whole road gets rebuilt every frame. vertex arrays make it cheap enough
    void buildRoadMesh(float travel)
    {
        roadMesh_.clear();
        cliffMesh_.clear();

        const float GRID_SPACING = 7.f;
        const int GRID_COUNT = (int)(Z_RANGE / GRID_SPACING) + 1;

        // water scanlines go in FIRST so the deck and cliffs paint over them
        for (int k = GRID_COUNT; k >= 0; k--)
        {
            float zgRaw = fmod(k * GRID_SPACING - travel, Z_RANGE);

            if (zgRaw < 0.f)
            {
                zgRaw += Z_RANGE;
            }

            float zg = zgRaw + Z_MIN;

            if (zg > Z_MAX)
            {
                continue;
            }

            float gY = projectY(zg);
            float gA = (gY - HORIZON_Y) / SEGMENT_FADE_PX;

            if (gA > 1.f)
            {
                gA = 1.f;
            }

            if (gA <= 0.f)
            {
                continue;
            }

            float gNear = (zg - 1.4f) / 0.6f;

            if (gNear < gA)
            {
                gA = gNear > 0.f ? gNear : 0.f;
            }

            uint8_t ga2 = static_cast<uint8_t>(gA * 150.f);
            sf::Color gridCol(GRID_LINE.r, GRID_LINE.g, GRID_LINE.b, ga2);
            float gth = 1.4f * (Z_MIN / zg) + 0.5f;

            roadMesh_.append(sf::Vertex({-260.f, gY - gth}, gridCol));
            roadMesh_.append(sf::Vertex({1540.f, gY - gth}, gridCol));
            roadMesh_.append(sf::Vertex({1540.f, gY + gth}, gridCol));
            roadMesh_.append(sf::Vertex({-260.f, gY - gth}, gridCol));
            roadMesh_.append(sf::Vertex({1540.f, gY + gth}, gridCol));
            roadMesh_.append(sf::Vertex({-260.f, gY + gth}, gridCol));
        }

        float yHorizon = projectY(Z_MAX);

        for (int i = 0; i < STRIP_COUNT; i++)
        {
            float rz1 = Z_MIN + i * STRIP_DZ;
            float rz2 = rz1 + STRIP_DZ;

            float ry1 = projectY(rz1);
            float ry2 = projectY(rz2);
            float rhw1 = projectHalfW(rz1);
            float rhw2 = projectHalfW(rz2);

            float rAlpha = ((ry1 + ry2) / 2.f - yHorizon) / ROAD_FADE_PX;

            if (rAlpha > 1.f)
            {
                rAlpha = 1.f;
            }

            if (rAlpha < 0.f)
            {
                rAlpha = 0.f;
            }

            // alternate shades per scrolled slot = free sense of momentum
            int sIdx = (int)floor((i * STRIP_DZ - travel) / STRIP_DZ);
            bool sEven = ((sIdx % 2) + 2) % 2 == 0;
            sf::Color baseC = sEven ? SLATE : CHARCOAL;
            sf::Color asphalt(baseC.r, baseC.g, baseC.b, static_cast<uint8_t>(rAlpha * 255.f));

            roadMesh_.append(sf::Vertex({CENTER_X - rhw1, ry1}, asphalt));
            roadMesh_.append(sf::Vertex({CENTER_X + rhw1, ry1}, asphalt));
            roadMesh_.append(sf::Vertex({CENTER_X + rhw2, ry2}, asphalt));
            roadMesh_.append(sf::Vertex({CENTER_X - rhw1, ry1}, asphalt));
            roadMesh_.append(sf::Vertex({CENTER_X + rhw2, ry2}, asphalt));
            roadMesh_.append(sf::Vertex({CENTER_X - rhw2, ry2}, asphalt));
        }

        for (int i = STRIP_COUNT - 1; i >= 0; i--)
        {
            float z1 = fmod(i * STRIP_DZ - travel, Z_RANGE);

            if (z1 < 0.f)
            {
                z1 += Z_RANGE;
            }

            z1 += Z_MIN;

            float z2 = z1 + STRIP_DZ * SEGMENT_DUTY;

            if (z2 > Z_MAX)
            {
                z2 = Z_MAX;
            }

            float y1 = projectY(z1);
            float y2 = projectY(z2);

            float alpha = ((y1 + y2) / 2.f - HORIZON_Y) / SEGMENT_FADE_PX;

            if (alpha > 1.f)
            {
                alpha = 1.f;
            }

            if (alpha < 0.f)
            {
                alpha = 0.f;
            }

            uint8_t fade = static_cast<uint8_t>(alpha * 255.f);

            // cliffs keep the pre-dissolve alpha so walls stay visible next to the car
            uint8_t fadeC = fade;

            // everything else melts away right before it passes the camera
            float nFade = (z1 - 1.2f) / 0.7f;

            if (nFade < 0.f)
            {
                nFade = 0.f;
            }

            if (nFade > 1.f)
            {
                nFade = 1.f;
            }

            alpha *= nFade;
            fade = static_cast<uint8_t>(alpha * 255.f);

            if (fade == 0)
            {
                continue;
            }

            sf::Color dashCol(255, 255, 255, fade);

            float hw1 = projectHalfW(z1);
            float hw2 = projectHalfW(z2);

            float zw2 = z1 + STRIP_DZ;

            if (zw2 > Z_MAX)
            {
                zw2 = Z_MAX;
            }

            float yw2 = projectY(zw2);
            float hww2 = projectHalfW(zw2);

            {
                // magenta glow band + hot white core = neon rail on a budget
                float gwA = RAIL_GLOW_W * (Z_MIN / z1);
                float gwB = RAIL_GLOW_W * (Z_MIN / zw2);
                float cwA = RAIL_CORE_W * (Z_MIN / z1);
                float cwB = RAIL_CORE_W * (Z_MIN / zw2);

                sf::Color glowCol(NEON_MAGENTA.r, NEON_MAGENTA.g, NEON_MAGENTA.b,
                                  static_cast<uint8_t>(alpha * 105.f));
                sf::Color coreCol(255, 235, 250, fade);

                for (int sideIdx = 0; sideIdx < 2; sideIdx++)
                {
                    float sign = (sideIdx == 0 ? -1.f : 1.f);

                    pushQuad(CENTER_X + sign * hw1, y1,
                             CENTER_X + sign * (hw1 + gwA), y1,
                             CENTER_X + sign * (hww2 + gwB), yw2,
                             CENTER_X + sign * hww2, yw2, glowCol);

                    pushQuad(CENTER_X + sign * hw1 - cwA, y1,
                             CENTER_X + sign * hw1 + cwA, y1,
                             CENTER_X + sign * hww2 + cwB, yw2,
                             CENTER_X + sign * hww2 - cwB, yw2, coreCol);
                }
            }

            float clH1 = 120.f * (Z_MIN / z1);
            float clH2 = 120.f * (Z_MIN / zw2);
            float clInA = (ROAD_HALF_W + RAIL_GLOW_W + 8.f) * (Z_MIN / z1);
            float clInB = (ROAD_HALF_W + RAIL_GLOW_W + 8.f) * (Z_MIN / zw2);
            float clOutA = (ROAD_HALF_W + RAIL_GLOW_W + 260.f) * (Z_MIN / z1);
            float clOutB = (ROAD_HALF_W + RAIL_GLOW_W + 260.f) * (Z_MIN / zw2);

            sf::Color brickTint(255, 255, 255, fadeC);

            for (int sideIdx = 0; sideIdx < 2; sideIdx++)
            {
                float sign = (sideIdx == 0 ? -1.f : 1.f);
                float xi1 = CENTER_X + sign * clInA;
                float xo1 = CENTER_X + sign * clOutA;
                float xi2 = CENTER_X + sign * clInB;
                float xo2 = CENTER_X + sign * clOutB;

                // uv v runs wall-height so bricks shrink toward the horizon naturally
                cliffMesh_.append(sf::Vertex({xi1, y1}, brickTint, sf::Vector2f{z1, clH1}));
                cliffMesh_.append(sf::Vertex({xi1, y1 - clH1}, brickTint, sf::Vector2f{z1, 0.f}));
                cliffMesh_.append(sf::Vertex({xi2, yw2 - clH2}, brickTint, sf::Vector2f{zw2, 0.f}));
                cliffMesh_.append(sf::Vertex({xi1, y1}, brickTint, sf::Vector2f{z1, clH1}));
                cliffMesh_.append(sf::Vertex({xi2, yw2 - clH2}, brickTint, sf::Vector2f{zw2, 0.f}));
                cliffMesh_.append(sf::Vertex({xi2, yw2}, brickTint, sf::Vector2f{zw2, clH2}));

                sf::Color capCol(255, 160, 205, fadeC);

                pushQuad(xi1, y1 - clH1,
                         xo1, y1 - clH1,
                         xo2, yw2 - clH2,
                         xi2, yw2 - clH2, capCol);
            }

            float d1 = DASH_HALF_W * (Z_MIN / z1);
            float d2 = DASH_HALF_W * (Z_MIN / z2);

            for (int laneIdx = 0; laneIdx < 2; laneIdx++)
            {
                float lx = (laneIdx == 0 ? -LANE_OFFSET : LANE_OFFSET);
                float cx1 = projectX(lx, z1);
                float cx2 = projectX(lx, z2);

                pushQuad(cx1 - d1, y1,
                         cx1 + d1, y1,
                         cx2 + d2, y2,
                         cx2 - d2, y2, dashCol);
            }
        }
    }

    void renderBackdrop(sf::RenderWindow &window, float camX)
    {
        backsp_.setPosition({-110.f + camX, -70.f});
        window.draw(backsp_);
        window.draw(waterGrad_);

        if (hasSun_)
        {
            sunSprite_.setPosition({CENTER_X + camX, HORIZON_Y});
            window.draw(sunSprite_);
        }

        for (const auto &st : silhouettes_)
        {
            float th = (float)st.tex->getSize().y;
            float tw = (float)st.tex->getSize().x;
            float w = tw * st.h / th;

            sf::Sprite sil(*st.tex);
            sil.setScale({w / tw, st.h / th});
            sil.setOrigin({tw / 2.f, th});
            sil.setPosition({st.x + camX, HORIZON_Y + st.sink});
            window.draw(sil);
        }

        // dark trapezoid under the deck so the road reads as solid ground
        {
            sf::VertexArray shadow(sf::PrimitiveType::Triangles);
            float shTopW = ROAD_HALF_W * 0.92f;
            float shBotW = ROAD_HALF_W * 1.9f;
            sf::Color shCol(5, 2, 12, 100);

            shadow.append(sf::Vertex({CENTER_X - shTopW, HORIZON_Y + 3}, shCol));
            shadow.append(sf::Vertex({CENTER_X + shTopW, HORIZON_Y + 3}, shCol));
            shadow.append(sf::Vertex({CENTER_X + shBotW, BOTTOM_Y + 95}, shCol));
            shadow.append(sf::Vertex({CENTER_X - shTopW, HORIZON_Y + 3}, shCol));
            shadow.append(sf::Vertex({CENTER_X + shBotW, BOTTOM_Y + 95}, shCol));
            shadow.append(sf::Vertex({CENTER_X - shBotW, BOTTOM_Y + 95}, shCol));

            window.draw(shadow);
        }
    }

    void renderGround(sf::RenderWindow &window)
    {
        if (brickTex_.getNativeHandle())
        {
            window.draw(cliffMesh_, &brickTex_);
        }

        window.draw(roadMesh_);
    }

private:
    struct SilhouetteTile
    {
        const sf::Texture *tex;
        float x;
        float h;
        float sink;
    };

    // random building/palm lineup, picked once at boot
    void buildSilhouettes()
    {
        silhouettes_.clear();
        float cursor = -260.f;

        while (cursor < 1560.f)
        {
            bool wantBuildings = (rand() % 2) == 0;
            const sf::Texture *tex = nullptr;

            if (wantBuildings && hasBuildings_)
            {
                tex = &buildingsTex_;
            }
            else if (!wantBuildings && hasPalms_)
            {
                tex = &palmsTex_;
            }
            else if (hasBuildings_)
            {
                tex = &buildingsTex_;
            }
            else if (hasPalms_)
            {
                tex = &palmsTex_;
            }

            if (!tex)
            {
                break;
            }

            bool isBuildingRow = (tex == &buildingsTex_);
            float th = (float)tex->getSize().y;
            float tw = (float)tex->getSize().x;
            float h = isBuildingRow ? (float)(110 + rand() % 70) : (float)(70 + rand() % 40);
            float w = tw * h / th;
            float sink = (float)(rand() % 15);

            silhouettes_.push_back({tex, cursor + w / 2.f, h, sink});
            cursor += w - 20.f;
        }
    }

    void buildWaterGradient()
    {
        const int W_BANDS = 8;
        const float WX0 = -260.f;
        const float WX1 = 1540.f;

        auto wCol = [](float t)
        {
            return sf::Color(
                static_cast<uint8_t>(WATER_TOP.r + (WATER_BOTTOM.r - WATER_TOP.r) * t),
                static_cast<uint8_t>(WATER_TOP.g + (WATER_BOTTOM.g - WATER_TOP.g) * t),
                static_cast<uint8_t>(WATER_TOP.b + (WATER_BOTTOM.b - WATER_TOP.b) * t),
                255);
        };

        for (int b = 0; b < W_BANDS; b++)
        {
            float t0 = (float)b / W_BANDS;
            float t1 = (float)(b + 1) / W_BANDS;
            sf::Color c0 = wCol(t0);
            sf::Color c1 = wCol(t1);
            float ya = HORIZON_Y + t0 * (BOTTOM_Y + 90.f - HORIZON_Y);
            float yb = HORIZON_Y + t1 * (BOTTOM_Y + 90.f - HORIZON_Y);

            waterGrad_.append(sf::Vertex({WX0, ya}, c0));
            waterGrad_.append(sf::Vertex({WX1, ya}, c0));
            waterGrad_.append(sf::Vertex({WX1, yb}, c1));
            waterGrad_.append(sf::Vertex({WX0, ya}, c0));
            waterGrad_.append(sf::Vertex({WX1, yb}, c1));
            waterGrad_.append(sf::Vertex({WX0, yb}, c1));
        }
    }

    // procedural 64x64 bricks, nearest-neighbor so it stays crunchy up close
    void buildBrickTexture()
    {
        sf::Image brickImg(sf::Vector2u{64, 64}, sf::Color(150, 34, 92));
        const sf::Color MORTAR(42, 8, 59);
        const sf::Color BRICK_ALT(122, 26, 76);

        for (unsigned int yy = 0; yy < 64; yy++)
        {
            for (unsigned int xx = 0; xx < 64; xx++)
            {
                int row = (int)(yy / 16);
                int inRow = (int)(yy % 16);
                int jointShift = (row % 2 == 0) ? 0 : 16;
                sf::Color c = ((xx + jointShift) % 32 < 3) ? MORTAR
                                                           : (inRow < 3) ? MORTAR
                                                           : (((xx + jointShift) / 32 + row) % 2 == 0 ? sf::Color(150, 34, 92)
                                                                                                      : BRICK_ALT);

                brickImg.setPixel(sf::Vector2u{xx, yy}, c);
            }
        }

        if (brickTex_.loadFromImage(brickImg))
        {
            brickTex_.setRepeated(true);
            brickTex_.setSmooth(false);
        }
    }

    void pushQuad(float x1, float y1, float x2, float y2,
                  float x3, float y3, float x4, float y4,
                  sf::Color c)
    {
        roadMesh_.append(sf::Vertex({x1, y1}, c));
        roadMesh_.append(sf::Vertex({x2, y2}, c));
        roadMesh_.append(sf::Vertex({x3, y3}, c));
        roadMesh_.append(sf::Vertex({x1, y1}, c));
        roadMesh_.append(sf::Vertex({x3, y3}, c));
        roadMesh_.append(sf::Vertex({x4, y4}, c));
    }

    sf::Sprite backsp_;
    sf::Texture buildingsTex_;
    bool hasBuildings_ = false;
    sf::Texture palmsTex_;
    bool hasPalms_ = false;
    vector<SilhouetteTile> silhouettes_;
    sf::Texture sunTex_;
    bool hasSun_ = false;
    sf::Sprite sunSprite_{sunTex_};
    sf::VertexArray waterGrad_{sf::PrimitiveType::Triangles};
    sf::VertexArray roadMesh_{sf::PrimitiveType::Triangles};
    sf::VertexArray cliffMesh_{sf::PrimitiveType::Triangles};
    sf::Texture brickTex_;
};

class Hud
{
public:
    Hud()
    {
        hasFont_ = font_.openFromFile("C:/Windows/Fonts/arial.ttf");
    }

    void drawPlaying(sf::RenderWindow &window, int scoreVal, int hiVal, float speed)
    {
        if (!hasFont_)
        {
            return;
        }

        sf::Text scoreText(font_, "SCORE " + pad6(scoreVal), 22);
        scoreText.setPosition({20.f, 12.f});
        scoreText.setFillColor(sf::Color(255, 235, 250));
        scoreText.setStyle(sf::Text::Bold);
        window.draw(scoreText);

        sf::Text hiText(font_, "HI " + pad6(hiVal), 22);
        auto hib = hiText.getLocalBounds();
        hiText.setOrigin({hib.position.x + hib.size.x, 0.f});
        hiText.setPosition({1260.f, 12.f});
        hiText.setFillColor(sf::Color(120, 100, 215));
        hiText.setStyle(sf::Text::Bold);
        window.draw(hiText);

        // analog dial: ticks light up EXACTLY when the needle reaches their angle,
        // same math for both so they physically cannot desync
        const int SEG_N = 12;
        const float gaugeR = 74.f;
        sf::Vector2f gaugeC{110.f, 720.f - 96.f};

        sf::CircleShape dial(gaugeR);
        dial.setOrigin({gaugeR, gaugeR});
        dial.setPosition(gaugeC);
        dial.setFillColor(sf::Color(10, 10, 18, 200));
        dial.setOutlineThickness(4.f);
        dial.setOutlineColor(NEON_MAGENTA);
        window.draw(dial);

        const float A0 = 135.f;
        const float SWEEP = 270.f;
        auto tickDir = [](float deg) -> sf::Vector2f
        {
            float rad = deg * 3.14159265f / 180.f;
            return {std::cos(rad), std::sin(rad)};
        };

        float spdRatio = speed / MAX_SPEED;

        for (int si = 0; si < SEG_N; si++)
        {
            float ang = A0 + SWEEP * ((float)si / (SEG_N - 1));
            sf::Vector2f dir = tickDir(ang);

            sf::RectangleShape tick({5.f, 15.f});
            tick.setOrigin({2.5f, 15.f});
            tick.setPosition(gaugeC + dir * 48.f);
            tick.setRotation(sf::degrees(ang - 90.f));

            bool on = (float)si / (SEG_N - 1) <= spdRatio + 0.0001f;

            if (on)
            {
                if (si < 7)
                {
                    tick.setFillColor(sf::Color(80, 240, 120));
                }
                else if (si < 10)
                {
                    tick.setFillColor(sf::Color(255, 220, 60));
                }
                else
                {
                    tick.setFillColor(sf::Color(255, 45, 45));
                }
            }
            else
            {
                tick.setFillColor(sf::Color(45, 45, 60, 230));
            }

            window.draw(tick);
        }

        float needleAng = A0 + SWEEP * spdRatio;

        sf::RectangleShape needle({4.f, gaugeR - 22.f});
        needle.setOrigin({2.f, gaugeR - 22.f});
        needle.setPosition(gaugeC);
        needle.setRotation(sf::degrees(needleAng + 90.f)); // rects point UP by default, trust
        needle.setFillColor(sf::Color(255, 235, 250));
        window.draw(needle);

        sf::CircleShape hub(6.f);
        hub.setOrigin({6.f, 6.f});
        hub.setPosition(gaugeC);
        hub.setFillColor(sf::Color(255, 220, 60));
        window.draw(hub);

        // x0.8 so max speed reads 240 km/h instead of something jet-fighter coded
        sf::Text kmhText(font_, std::to_string((int)(speed * 0.8f)), 24);
        auto kb = kmhText.getLocalBounds();
        kmhText.setOrigin({kb.position.x + kb.size.x / 2.f,
                           kb.position.y + kb.size.y / 2.f});
        kmhText.setPosition({gaugeC.x, gaugeC.y + 38.f});
        kmhText.setFillColor(sf::Color(255, 255, 255));
        kmhText.setStyle(sf::Text::Bold);
        window.draw(kmhText);

        sf::Text kmhLabel(font_, "KM/H", 12);
        auto klb = kmhLabel.getLocalBounds();
        kmhLabel.setOrigin({klb.position.x + klb.size.x / 2.f,
                            klb.position.y + klb.size.y / 2.f});
        kmhLabel.setPosition({gaugeC.x, gaugeC.y + 56.f});
        kmhLabel.setFillColor(sf::Color(150, 150, 170));
        kmhLabel.setStyle(sf::Text::Bold);
        window.draw(kmhLabel);
    }

    void drawMenu(sf::RenderWindow &window, int menuIndex, bool showHighscore, int hiVal)
    {
        if (!hasFont_)
        {
            return;
        }

        sf::RectangleShape dim({1280.f, 720.f});
        dim.setFillColor(sf::Color(6, 4, 14, 165));
        window.draw(dim);

        if (showHighscore)
        {
            sf::RectangleShape frameA({520.f, 300.f});
            frameA.setPosition({CENTER_X - 260.f, 200.f});
            frameA.setFillColor(sf::Color(10, 8, 22, 230));
            frameA.setOutlineThickness(5.f);
            frameA.setOutlineColor(NEON_MAGENTA);
            window.draw(frameA);

            sf::Text hsTitle(font_, "HIGH SCORE", 44);
            centerText(hsTitle, 270.f);
            hsTitle.setFillColor(sf::Color(255, 220, 60));
            hsTitle.setStyle(sf::Text::Bold);
            window.draw(hsTitle);

            sf::Text hsVal(font_, pad6(hiVal), 58);
            centerText(hsVal, 350.f);
            hsVal.setFillColor(sf::Color(255, 235, 250));
            hsVal.setStyle(sf::Text::Bold);
            window.draw(hsVal);

            sf::Text escHint(font_, "PRESS ESC TO GO BACK", 20);
            centerText(escHint, 440.f);
            escHint.setFillColor(sf::Color(160, 160, 180));
            window.draw(escHint);
        }
        else
        {
            sf::Text titleShadow(font_, "HEAVY RACING", 84);
            centerText(titleShadow, 152.f);
            titleShadow.setFillColor(sf::Color(255, 94, 0));
            titleShadow.setStyle(sf::Text::Bold);
            titleShadow.move(sf::Vector2f(5.f, 5.f));
            window.draw(titleShadow);

            sf::Text title(font_, "HEAVY RACING", 84);
            centerText(title, 148.f);
            title.setFillColor(NEON_MAGENTA);
            title.setStyle(sf::Text::Bold);
            window.draw(title);

            const char *options[3] = {"START", "HIGH SCORE", "QUIT"};

            for (int oi = 0; oi < 3; oi++)
            {
                string label = (menuIndex == oi ? "> " : "") + std::string(options[oi]) +
                               (menuIndex == oi ? " <" : "");

                sf::Text opt(font_, label, 36);
                centerText(opt, 340.f + oi * 62.f);
                opt.setFillColor(menuIndex == oi ? sf::Color(255, 220, 60)
                                                 : sf::Color(200, 200, 215));
                opt.setStyle(sf::Text::Bold);
                window.draw(opt);
            }

            sf::Text foot(font_, "W/S SELECT    ENTER CONFIRM    ESC PAUSE IN GAME", 18);
            centerText(foot, 640.f);
            foot.setFillColor(sf::Color(150, 150, 170));
            window.draw(foot);
        }
    }

    void drawGameOver(sf::RenderWindow &window, int scoreVal, int hiVal, float totalT)
    {
        sf::RectangleShape dim({1280.f, 720.f});
        dim.setFillColor(sf::Color(10, 4, 10, 165));
        window.draw(dim);

        sf::RectangleShape frameA({560.f, 380.f});
        frameA.setPosition({CENTER_X - 280.f, 170.f});
        frameA.setFillColor(sf::Color(12, 6, 16, 235));
        frameA.setOutlineThickness(6.f);
        frameA.setOutlineColor(sf::Color(255, 94, 0));
        window.draw(frameA);

        sf::RectangleShape frameB({544.f, 364.f});
        frameB.setPosition({CENTER_X - 272.f, 178.f});
        frameB.setFillColor(sf::Color::Transparent);
        frameB.setOutlineThickness(3.f);
        frameB.setOutlineColor(NEON_MAGENTA);
        window.draw(frameB);

        if (!hasFont_)
        {
            return;
        }

        sf::Text titleShadow(font_, "GAME OVER", 72);
        centerText(titleShadow, 262.f);
        titleShadow.setFillColor(sf::Color(120, 0, 50));
        titleShadow.setStyle(sf::Text::Bold);
        titleShadow.move(sf::Vector2f(4.f, 4.f));
        window.draw(titleShadow);

        sf::Text title(font_, "GAME OVER", 72);
        centerText(title, 258.f);
        title.setFillColor(sf::Color::White);
        title.setStyle(sf::Text::Bold);
        window.draw(title);

        sf::Text scoreText(font_, "SCORE " + pad6(scoreVal), 32);
        centerText(scoreText, 350.f);
        scoreText.setFillColor(sf::Color(90, 230, 255));
        scoreText.setStyle(sf::Text::Bold);
        window.draw(scoreText);

        sf::Text bestText(font_, "BEST  " + pad6(hiVal), 32);
        centerText(bestText, 398.f);
        bestText.setFillColor(sf::Color(255, 220, 60));
        bestText.setStyle(sf::Text::Bold);
        window.draw(bestText);

        // blink the prompt so people actually notice it
        if (fmod(totalT, 1.1f) < 0.7f)
        {
            sf::Text hint(font_, "R RETRY    ESC MENU", 24);
            centerText(hint, 480.f);
            hint.setFillColor(sf::Color(230, 230, 240));
            hint.setStyle(sf::Text::Bold);
            window.draw(hint);
        }
    }

private:
    void centerText(sf::Text &t, float y) const
    {
        auto b = t.getLocalBounds();
        t.setOrigin({b.position.x + b.size.x / 2.f,
                     b.position.y + b.size.y / 2.f});
        t.setPosition({CENTER_X, y});
    }

    sf::Font font_;
    bool hasFont_ = false;
};

class Game
{
public:
    Game(const sf::Texture &backTex, const sf::Texture &playerTex)
        : window_(sf::VideoMode({1280, 720}), "Heavy Racing"),
          camera_(sf::FloatRect({0.f, 0.f}, {1280.f, 720.f})),
          backTex_(backTex),
          playerTex_(playerTex),
          highscore_(),
          player_(playerTex),
          traffic_(playerTex),
          world_(backTex)
    {
        hasSmoke_ = smokeTex_.loadFromFile("assets/Smoke Frame 2.png");

        traffic_.fillToTarget(NPC_TARGET);
    }

    int run()
    {
        while (window_.isOpen())
        {
            handleEvents();

            float deltaTime = clock_.restart().asSeconds();

            // alt-tab guard: huge dt spikes would teleport everything
            if (deltaTime > 0.05f)
            {
                deltaTime = 0.05f;
            }

            update(deltaTime);
            updateCamera(deltaTime);
            render(deltaTime);
        }

        return 0;
    }

private:
    void handleEvents()
    {
        while (const std::optional event = window_.pollEvent())
        {
            if (event->is<sf::Event::Closed>())
            {
                window_.close();
            }

            if (const auto *keyPressed = event->getIf<sf::Event::KeyPressed>())
            {
                handleKeyPressed(keyPressed->code);
            }
        }
    }

    void handleKeyPressed(sf::Keyboard::Key key)
    {
        switch (state_)
        {
        case GameState::Menu:
            if (showHighscore_)
            {
                if (key == sf::Keyboard::Key::Escape ||
                    key == sf::Keyboard::Key::Enter)
                {
                    showHighscore_ = false;
                }
            }
            else
            {
                if (key == sf::Keyboard::Key::W ||
                    key == sf::Keyboard::Key::Up)
                {
                    menuIndex_ = (menuIndex_ + 2) % 3;
                }
                else if (key == sf::Keyboard::Key::S ||
                         key == sf::Keyboard::Key::Down)
                {
                    menuIndex_ = (menuIndex_ + 1) % 3;
                }
                else if (key == sf::Keyboard::Key::Enter ||
                         key == sf::Keyboard::Key::Space)
                {
                    if (menuIndex_ == 0)
                    {
                        startRun();
                    }
                    else if (menuIndex_ == 1)
                    {
                        showHighscore_ = true;
                    }
                    else
                    {
                        window_.close();
                    }
                }
            }
            break;

        case GameState::Playing:
            if (key == sf::Keyboard::Key::Escape)
            {
                highscore_.submit(scoreVal_);
                state_ = GameState::Menu;
            }
            break;

        case GameState::GameOver:
            if (key == sf::Keyboard::Key::R)
            {
                startRun();
            }
            else if (key == sf::Keyboard::Key::Escape)
            {
                state_ = GameState::Menu;
            }
            break;
        }
    }

    void startRun()
    {
        state_ = GameState::Playing;
        speed_ = MIN_SPEED;
        runTime_ = 0.f;
        scoreVal_ = 0;
        spawnCooldown_ = 0.f;
        camX_ = 0.f;
        zoomCur_ = 1.f;

        player_.reset();
        smokes_.clear();
        traffic_.clear();
        traffic_.fillToTarget(NPC_TARGET);
    }

    void update(float deltaTime)
    {
        bool playing = (state_ == GameState::Playing);

        if (playing)
        {
            bool accelerating = sf::Keyboard::isKeyPressed(sf::Keyboard::Key::W) ||
                                sf::Keyboard::isKeyPressed(sf::Keyboard::Key::Up);

            bool braking = sf::Keyboard::isKeyPressed(sf::Keyboard::Key::S) ||
                           sf::Keyboard::isKeyPressed(sf::Keyboard::Key::Down);

            if (accelerating)
            {
                speed_ += ACCEL_RATE * deltaTime;
            }
            else if (braking)
            {
                speed_ -= BRAKE_RATE * deltaTime;
            }
            else
            {
                // hands off the keys? settle into cruise speed on ur own
                if (speed_ < CRUISE_SPEED)
                {
                    speed_ += ACCEL_RATE * deltaTime;

                    if (speed_ > CRUISE_SPEED)
                    {
                        speed_ = CRUISE_SPEED;
                    }
                }
                else
                {
                    speed_ -= COAST_RATE * deltaTime;

                    if (speed_ < CRUISE_SPEED)
                    {
                        speed_ = CRUISE_SPEED;
                    }
                }
            }

            if (speed_ > MAX_SPEED)
            {
                speed_ = MAX_SPEED;
            }

            if (speed_ < MIN_SPEED)
            {
                speed_ = MIN_SPEED;
            }
        }
        else
        {
            speed_ = 0.f;
        }

        cout << "Speed: " << (int)speed_ << '\n'; // temp debug, rip out before shipping

        int steerDir = 0;

        if (playing && (sf::Keyboard::isKeyPressed(sf::Keyboard::Key::A) ||
                        sf::Keyboard::isKeyPressed(sf::Keyboard::Key::Left)))
        {
            steerDir = -1;
            player_.steer(deltaTime, -1);
        }

        if (playing && (sf::Keyboard::isKeyPressed(sf::Keyboard::Key::D) ||
                        sf::Keyboard::isKeyPressed(sf::Keyboard::Key::Right)))
        {
            steerDir = 1;
            player_.steer(deltaTime, 1);
        }

        bool brakingNow = sf::Keyboard::isKeyPressed(sf::Keyboard::Key::S) ||
                          sf::Keyboard::isKeyPressed(sf::Keyboard::Key::Down);

        // sideways only counts when braking AND steering, otherwise why r u drifting
        float driftTarget = 0.f;

        if (playing && brakingNow && steerDir != 0)
        {
            driftTarget = steerDir * 14.f;
        }

        player_.applyDrift(deltaTime, driftTarget);

        float playerY = player_.position().y;
        float roadHalf = ROAD_HALF_W * (playerY - HORIZON_Y) / (BOTTOM_Y - HORIZON_Y);

        player_.clampX(CENTER_X - roadHalf, CENTER_X + roadHalf);

        if (playing)
        {
            travel_ += speed_ * SCROLL_GAIN * deltaTime;
            runTime_ += deltaTime;
            scoreVal_ = (int)(runTime_ * 10.f);

            // every 15s things get worse. classic difficulty ramp
            int tier = min(7, (int)(runTime_ / 15.f));
            int targetNpc = NPC_TARGET + tier * 2;

            spawnCooldown_ -= deltaTime;

            if (traffic_.count() < (size_t)targetNpc && spawnCooldown_ <= 0.f)
            {
                spawnCooldown_ = traffic_.trySpawn()
                                     ? (0.15f + (rand() % 70) / 100.f) / (1.f + tier * 0.12f)
                                     : 0.05f;
            }

            smokes_.tryEmit(deltaTime, hasSmoke_ && speed_ >= 240.f,
                            player_.position(), player_.width(), player_.height());

            traffic_.update(deltaTime, speed_);

            float pLeft = player_.position().x - player_.width() / 2.f;
            float pRight = player_.position().x + player_.width() / 2.f;
            float pBottom = player_.position().y;
            float pTop = pBottom - player_.height() * player_.baseFrac();

            if (traffic_.checkHit(pLeft, pRight, pTop, pBottom,
                                  player_.width(), player_.height()))
            {
                state_ = GameState::GameOver;
                highscore_.submit(scoreVal_);
            }
        }

        totalT_ += deltaTime;
        smokes_.advance(deltaTime);
    }

    // lazy camera follow + speed zoom-out + shake past 80% for drama
    void updateCamera(float deltaTime)
    {
        float carCenterX = player_.position().x;
        float targetCamX = (carCenterX - CENTER_X) * 0.3f;

        if (targetCamX > 90.f)
        {
            targetCamX = 90.f;
        }

        if (targetCamX < -90.f)
        {
            targetCamX = -90.f;
        }

        float camLerp = deltaTime * 6.f;

        if (camLerp > 1.f)
        {
            camLerp = 1.f;
        }

        camX_ += (targetCamX - camX_) * camLerp;

        float speedRatio = speed_ / MAX_SPEED;
        float shakeAmp = 0.f;

        if (speedRatio > 0.8f)
        {
            shakeAmp = (speedRatio - 0.8f) / 0.2f * 1.2f;
        }

        float shakeX = (((rand() % 201) - 100) / 100.f) * shakeAmp;
        float shakeY = (((rand() % 201) - 100) / 100.f) * shakeAmp;

        float zoomTarget = 1.f + 0.09f * speedRatio * speedRatio;
        zoomCur_ += (zoomTarget - zoomCur_) * camLerp;

        camera_.setSize(sf::Vector2f{1280.f * zoomCur_, 720.f * zoomCur_});
        camera_.setCenter({CENTER_X + camX_ + shakeX, 360.f + shakeY});
        window_.setView(camera_);
    }

    // draw order is load bearing: world -> cars -> smoke -> player -> ui. dont shuffle
    void render(float deltaTime)
    {
        window_.setView(camera_);

        world_.buildRoadMesh(travel_);

        window_.clear();

        world_.renderBackdrop(window_, camX_);
        world_.renderGround(window_);

        traffic_.draw(window_);

        if (hasSmoke_)
        {
            smokes_.draw(window_, smokeTex_);
        }

        player_.drawShadow(window_);
        player_.draw(window_);

        window_.setView(window_.getDefaultView());

        if (state_ == GameState::Playing)
        {
            hud_.drawPlaying(window_, scoreVal_, highscore_.value(), speed_);
        }
        else if (state_ == GameState::Menu)
        {
            hud_.drawMenu(window_, menuIndex_, showHighscore_, highscore_.value());
        }
        else
        {
            hud_.drawGameOver(window_, scoreVal_, highscore_.value(), totalT_);
        }

        window_.display();
    }

    sf::RenderWindow window_;
    sf::View camera_;
    sf::Clock clock_;
    float camX_ = 0.f;
    float zoomCur_ = 1.f;
    const sf::Texture &backTex_;
    const sf::Texture &playerTex_;
    Highscore highscore_;
    PlayerCar player_;
    TrafficManager traffic_;
    World world_;
    SmokeSystem smokes_;
    Hud hud_;
    sf::Texture smokeTex_;
    bool hasSmoke_ = false;

    GameState state_ = GameState::Menu;
    int menuIndex_ = 0;
    bool showHighscore_ = false;
    float runTime_ = 0.f;
    int scoreVal_ = 0;
    float travel_ = 0.f;
    float speed_ = MIN_SPEED;
    float totalT_ = 0.f;
    float spawnCooldown_ = 0.f;
};

int main()
{
    srand((unsigned)time(nullptr));

    // no textures = no game, dip early
    sf::Texture backTex;

    if (!backTex.loadFromFile("assets/back.png"))
    {
        return 1;
    }

    sf::Texture playerTex;

    if (!playerTex.loadFromFile("assets/player.png"))
    {
        return 1;
    }

    Game game(backTex, playerTex);
    return game.run();
}
