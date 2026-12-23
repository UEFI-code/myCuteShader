#include <GLUT/glut.h>
#include <OpenGL/gl.h>
#include <OpenGL/glu.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static const int kDoorCount = 32;
static const int kCableCount = 144;
static const int kBoltPointCount = 19;
static const int kBranchCount = 4;
static const int kBranchPointCount = 7;
static const int kVerticalBoltCount = 4;
static const int kVerticalBranchCount = 3;
static const float kPi = 3.14159265f;
static const float kRoomRadius = 10.0f;
static const float kDoorHalfWidth = 0.80f;
static const float kCubeHalfSize = 1.75f;
static const float kCubeCenterY = 1.80f;

struct Door {
    float closure;
    bool triggered;
    bool failed;
};

struct Cable {
    float startX;
    float startY;
    float startZ;
    float endX;
    float endY;
    float endZ;
    float bend;
    float arc;
    int color;
};

struct LightningBolt {
    float x[kBoltPointCount];
    float z[kBoltPointCount];
    float branchX[kBranchCount][kBranchPointCount];
    float branchZ[kBranchCount][kBranchPointCount];
    int startMs;
    int endMs;
    int nextMs;
};

struct VerticalBolt {
    float x[kBoltPointCount];
    float y[kBoltPointCount];
    float z[kBoltPointCount];
    float branchX[kVerticalBranchCount][kBranchPointCount];
    float branchY[kVerticalBranchCount][kBranchPointCount];
    float branchZ[kVerticalBranchCount][kBranchPointCount];
    int branchOrigin[kVerticalBranchCount];
    int startMs;
    int endMs;
    int nextMs;
};

static Door doors[kDoorCount];
static Cable cables[kCableCount];
static LightningBolt floorBolt;
static LightningBolt ceilingBolt;
static VerticalBolt verticalBolts[kVerticalBoltCount];
static float playerX = 0.0f;
static float playerZ = -4.2f;
static float targetX = playerX;
static float targetZ = playerZ;
static float yaw = kPi;
static float targetYaw = kPi;
static float windowWidth = 800.0f;
static float windowHeight = 600.0f;
static int lastUpdateMs = 0;
static int quakeStartMs = 0;
static int quakeEndMs = 0;
static int nextQuakeMs = 0;
static float realTime = 0.0f;

float randomRange(float minimum, float maximum) {
    return minimum + (maximum - minimum) * (float)rand() / (float)RAND_MAX;
}

void createBolt(LightningBolt& bolt, int now) {
    float outerAngle = randomRange(0.0f, 2.0f * kPi);
    float innerAngle = outerAngle + randomRange(-0.9f, 0.9f);
    float outerRadius = randomRange(7.0f, 9.5f);
    float innerRadius = randomRange(0.3f, 3.5f);
    float startX = cosf(outerAngle) * outerRadius;
    float startZ = sinf(outerAngle) * outerRadius;
    float endX = cosf(innerAngle) * innerRadius;
    float endZ = sinf(innerAngle) * innerRadius;
    if (rand() % 2 == 0) {
        float swapX = startX;
        float swapZ = startZ;
        startX = endX;
        startZ = endZ;
        endX = swapX;
        endZ = swapZ;
    }

    float dx = endX - startX;
    float dz = endZ - startZ;
    float length = sqrtf(dx * dx + dz * dz);
    float perpendicularX = length > 0.001f ? -dz / length : 0.0f;
    float perpendicularZ = length > 0.001f ? dx / length : 0.0f;
    for (int i = 0; i < kBoltPointCount; ++i) {
        float t = (float)i / (float)(kBoltPointCount - 1);
        float jag = randomRange(-0.75f, 0.75f) * sinf(kPi * t);
        bolt.x[i] = startX + dx * t + perpendicularX * jag;
        bolt.z[i] = startZ + dz * t + perpendicularZ * jag;
    }

    for (int branch = 0; branch < kBranchCount; ++branch) {
        int originIndex = 2 + rand() % (kBoltPointCount - 5);
        float angle = randomRange(0.0f, 2.0f * kPi);
        float branchLength = randomRange(0.7f, 2.2f);
        for (int point = 0; point < kBranchPointCount; ++point) {
            float t = (float)point / (float)(kBranchPointCount - 1);
            float jag = randomRange(-0.16f, 0.16f) * sinf(kPi * t);
            bolt.branchX[branch][point] = bolt.x[originIndex] +
                cosf(angle) * branchLength * t - sinf(angle) * jag;
            bolt.branchZ[branch][point] = bolt.z[originIndex] +
                sinf(angle) * branchLength * t + cosf(angle) * jag;
        }
    }

    bolt.startMs = now;
    bolt.endMs = now + 180 + rand() % 260;
}

void createVerticalBolt(VerticalBolt& bolt, int now) {
    float angle = randomRange(0.0f, 2.0f * kPi);
    float radius = randomRange(3.0f, 9.2f);
    float centerX = cosf(angle) * radius;
    float centerZ = sinf(angle) * radius;
    float radialX = cosf(angle);
    float radialZ = sinf(angle);
    float tangentX = -radialZ;
    float tangentZ = radialX;
    bool fromCeiling = rand() % 2 == 0;
    const float floorY = 0.035f;
    const float ceilingY = 5.16f;

    for (int i = 0; i < kBoltPointCount; ++i) {
        float t = (float)i / (float)(kBoltPointCount - 1);
        float envelope = sinf(kPi * t);
        float radialJitter = randomRange(-0.25f, 0.25f) * envelope;
        float tangentJitter = randomRange(-0.42f, 0.42f) * envelope;
        bolt.x[i] = centerX + radialX * radialJitter + tangentX * tangentJitter;
        bolt.z[i] = centerZ + radialZ * radialJitter + tangentZ * tangentJitter;
        bolt.y[i] = fromCeiling
            ? ceilingY - (ceilingY - floorY) * t
            : floorY + (ceilingY - floorY) * t;
    }

    for (int branch = 0; branch < kVerticalBranchCount; ++branch) {
        int origin = 3 + rand() % (kBoltPointCount - 6);
        bolt.branchOrigin[branch] = origin;
        float branchAngle = randomRange(0.0f, 2.0f * kPi);
        float branchLength = randomRange(0.45f, 1.35f);
        float verticalDirection = rand() % 2 == 0 ? -1.0f : 1.0f;
        for (int point = 0; point < kBranchPointCount; ++point) {
            float t = (float)point / (float)(kBranchPointCount - 1);
            float envelope = sinf(kPi * t);
            float jitter = randomRange(-0.13f, 0.13f) * envelope;
            bolt.branchX[branch][point] = bolt.x[origin] +
                cosf(branchAngle) * branchLength * t - sinf(branchAngle) * jitter;
            bolt.branchZ[branch][point] = bolt.z[origin] +
                sinf(branchAngle) * branchLength * t + cosf(branchAngle) * jitter;
            bolt.branchY[branch][point] = fmaxf(floorY, fminf(ceilingY,
                bolt.y[origin] + verticalDirection * 0.75f * t));
        }
    }

    bolt.startMs = now;
    bolt.endMs = now + 240 + rand() % 320;
}

void drawVerticalBolt(const VerticalBolt& bolt, int now) {
    if (now < bolt.startMs || now >= bolt.endMs) {
        return;
    }

    float age = (float)(now - bolt.startMs) / (float)(bolt.endMs - bolt.startMs);
    float front = fminf(age * 2.8f, 1.0f);
    float fade = 1.0f - age * 0.55f;
    int visiblePoint = (int)(front * (float)(kBoltPointCount - 1));

    glLineWidth(7.0f);
    glColor4f(1.0f, 0.005f, 0.018f, 0.12f * fade);
    glBegin(GL_LINE_STRIP);
    for (int point = 0; point <= visiblePoint; ++point) {
        glVertex3f(bolt.x[point], bolt.y[point], bolt.z[point]);
    }
    glEnd();

    glLineWidth(2.2f);
    glColor4f(1.0f, 0.24f, 0.27f, 0.95f * fade);
    glBegin(GL_LINE_STRIP);
    for (int point = 0; point <= visiblePoint; ++point) {
        glVertex3f(bolt.x[point], bolt.y[point], bolt.z[point]);
    }
    glEnd();

    for (int branch = 0; branch < kVerticalBranchCount; ++branch) {
        float originProgress = (float)bolt.branchOrigin[branch] / (float)(kBoltPointCount - 1);
        float branchFront = fminf(fmaxf((front - originProgress) * 2.5f, 0.0f), 1.0f);
        int branchVisiblePoint = (int)(branchFront * (float)(kBranchPointCount - 1));
        glLineWidth(5.0f);
        glColor4f(1.0f, 0.01f, 0.025f, 0.10f * fade);
        glBegin(GL_LINE_STRIP);
        for (int point = 0; point <= branchVisiblePoint; ++point) {
            glVertex3f(bolt.branchX[branch][point], bolt.branchY[branch][point], bolt.branchZ[branch][point]);
        }
        glEnd();
        glLineWidth(1.6f);
        glColor4f(1.0f, 0.27f, 0.30f, 0.85f * fade);
        glBegin(GL_LINE_STRIP);
        for (int point = 0; point <= branchVisiblePoint; ++point) {
            glVertex3f(bolt.branchX[branch][point], bolt.branchY[branch][point], bolt.branchZ[branch][point]);
        }
        glEnd();
    }
}

void drawVerticalBolts() {
    int now = (int)(realTime * 1000.0f);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    glDepthMask(GL_FALSE);
    for (int i = 0; i < kVerticalBoltCount; ++i) {
        drawVerticalBolt(verticalBolts[i], now);
    }
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glLineWidth(1.0f);
}

void drawBolt(const LightningBolt& bolt, bool onCeiling) {
    int now = (int)(realTime * 1000.0f);
    if (now < bolt.startMs || now >= bolt.endMs) {
        return;
    }

    float progress = (float)(now - bolt.startMs) / (float)(bolt.endMs - bolt.startMs);
    float intensity = 0.45f + 0.55f * fabsf(sinf(realTime * 90.0f));
    float y = onCeiling ? 5.17f : 0.026f;
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    glDepthMask(GL_FALSE);

    glLineWidth(8.0f);
    glColor4f(1.0f, 0.005f, 0.02f, 0.10f * intensity);
    glBegin(GL_LINE_STRIP);
    for (int i = 0; i < kBoltPointCount; ++i) {
        glVertex3f(bolt.x[i], y, bolt.z[i]);
    }
    glEnd();
    for (int branch = 0; branch < kBranchCount; ++branch) {
        glBegin(GL_LINE_STRIP);
        for (int point = 0; point < kBranchPointCount; ++point) {
            glVertex3f(bolt.branchX[branch][point], y, bolt.branchZ[branch][point]);
        }
        glEnd();
    }

    float coreAlpha = (1.0f - progress * 0.45f) * intensity;
    glLineWidth(2.0f);
    glColor4f(1.0f, 0.20f, 0.24f, coreAlpha);
    glBegin(GL_LINE_STRIP);
    for (int i = 0; i < kBoltPointCount; ++i) {
        glVertex3f(bolt.x[i], y, bolt.z[i]);
    }
    glEnd();
    for (int branch = 0; branch < kBranchCount; ++branch) {
        glBegin(GL_LINE_STRIP);
        for (int point = 0; point < kBranchPointCount; ++point) {
            glVertex3f(bolt.branchX[branch][point], y, bolt.branchZ[branch][point]);
        }
        glEnd();
    }

    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

void updateEffects(int now) {
    if (now >= floorBolt.nextMs) {
        createBolt(floorBolt, now);
        floorBolt.nextMs = floorBolt.endMs + 900 + rand() % 2600;
    }
    if (now >= ceilingBolt.nextMs) {
        createBolt(ceilingBolt, now);
        ceilingBolt.nextMs = ceilingBolt.endMs + 1300 + rand() % 3200;
    }
    for (int i = 0; i < kVerticalBoltCount; ++i) {
        if (now >= verticalBolts[i].nextMs) {
            createVerticalBolt(verticalBolts[i], now);
            verticalBolts[i].nextMs = verticalBolts[i].endMs + 220 + rand() % 520;
        }
    }
    if (now >= nextQuakeMs) {
        quakeStartMs = now;
        quakeEndMs = now + 250 + rand() % 650;
        nextQuakeMs = quakeEndMs + 3000 + rand() % 7000;
    }
}

void drawBox(float x, float y, float z, float width, float height, float depth) {
    glPushMatrix();
    glTranslatef(x, y, z);
    glScalef(width, height, depth);
    glutSolidCube(1.0f);
    glPopMatrix();
}

void drawDoorTransform(int index) {
    float angle = 2.0f * kPi * (float)index / (float)kDoorCount;
    float cosine = cosf(angle);
    float sine = sinf(angle);
    GLfloat transform[16] = {
        sine, 0.0f, -cosine, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f,
        cosine, 0.0f, sine, 0.0f,
        kRoomRadius * cosine, 0.0f, kRoomRadius * sine, 1.0f
    };
    glMultMatrixf(transform);
}

void initializeCables() {
    for (int i = 0; i < kCableCount; ++i) {
        Cable& cable = cables[i];
        cable.startX = randomRange(-kCubeHalfSize, kCubeHalfSize);
        cable.startY = randomRange(-kCubeHalfSize, kCubeHalfSize) + kCubeCenterY;
        cable.startZ = randomRange(-kCubeHalfSize, kCubeHalfSize);

        switch (rand() % 6) {
            case 0: cable.startX = -kCubeHalfSize; break;
            case 1: cable.startX = kCubeHalfSize; break;
            case 2: cable.startY = kCubeCenterY - kCubeHalfSize; break;
            case 3: cable.startY = kCubeCenterY + kCubeHalfSize; break;
            case 4: cable.startZ = -kCubeHalfSize; break;
            default: cable.startZ = kCubeHalfSize; break;
        }

        float angle = randomRange(0.0f, 2.0f * kPi);
        float radius = randomRange(3.1f, 9.5f);
        cable.endX = cosf(angle) * radius;
        cable.endY = randomRange(0.06f, 0.65f);
        cable.endZ = sinf(angle) * radius;
        cable.bend = randomRange(-0.7f, 0.7f);
        cable.arc = randomRange(0.08f, 0.55f);
        cable.color = rand() % 3;
    }
}

void drawFloor() {
    glColor3f(0.035f, 0.018f, 0.012f);
    glBegin(GL_TRIANGLE_FAN);
    glVertex3f(0.0f, 0.0f, 0.0f);
    for (int i = 0; i <= 128; ++i) {
        float angle = 2.0f * kPi * (float)i / 128.0f;
        glVertex3f(cosf(angle) * kRoomRadius, 0.0f, sinf(angle) * kRoomRadius);
    }
    glEnd();

    glLineWidth(1.0f);
    glBegin(GL_LINES);
    for (int ring = 1; ring < 10; ++ring) {
        float radius = (float)ring;
        glColor3f(0.12f, 0.055f, 0.022f);
        for (int segment = 0; segment < 128; ++segment) {
            float a0 = 2.0f * kPi * (float)segment / 128.0f;
            float a1 = 2.0f * kPi * (float)(segment + 1) / 128.0f;
            glVertex3f(cosf(a0) * radius, 0.012f, sinf(a0) * radius);
            glVertex3f(cosf(a1) * radius, 0.012f, sinf(a1) * radius);
        }
    }
    for (int spoke = 0; spoke < 64; ++spoke) {
        float angle = 2.0f * kPi * (float)spoke / 64.0f;
        glColor3f(0.09f, 0.042f, 0.02f);
        glVertex3f(0.0f, 0.013f, 0.0f);
        glVertex3f(cosf(angle) * kRoomRadius, 0.013f, sinf(angle) * kRoomRadius);
    }
    glEnd();
    drawBolt(floorBolt, false);
}

void drawCeiling() {
    const float ceilingY = 5.2f;
    glColor3f(0.012f, 0.085f, 0.10f);
    glBegin(GL_TRIANGLE_FAN);
    glVertex3f(0.0f, ceilingY, 0.0f);
    for (int i = 0; i <= 128; ++i) {
        float angle = 2.0f * kPi * (float)i / 128.0f;
        glVertex3f(cosf(angle) * kRoomRadius, ceilingY, sinf(angle) * kRoomRadius);
    }
    glEnd();

    glColor3f(0.02f, 0.20f, 0.22f);
    glBegin(GL_LINES);
    for (int i = 0; i < kDoorCount; ++i) {
        float angle = 2.0f * kPi * (float)i / (float)kDoorCount;
        glVertex3f(0.0f, ceilingY - 0.01f, 0.0f);
        glVertex3f(cosf(angle) * kRoomRadius, ceilingY - 0.01f, sinf(angle) * kRoomRadius);
    }
    glEnd();
    drawBolt(ceilingBolt, true);
}

void drawCorridor() {
    const float endZ = 9.0f;
    const float ceilingY = 5.2f;

    glColor3f(0.018f, 0.012f, 0.012f);
    glBegin(GL_QUADS);
    glVertex3f(-0.84f, 0.015f, 0.12f);
    glVertex3f(0.84f, 0.015f, 0.12f);
    glVertex3f(0.84f, 0.015f, endZ);
    glVertex3f(-0.84f, 0.015f, endZ);
    glEnd();

    glColor3f(0.015f, 0.12f, 0.14f);
    glBegin(GL_QUADS);
    glVertex3f(-0.84f, ceilingY, 0.12f);
    glVertex3f(0.84f, ceilingY, 0.12f);
    glVertex3f(0.84f, ceilingY, endZ);
    glVertex3f(-0.84f, ceilingY, endZ);
    glEnd();

    glColor3f(0.008f, 0.025f, 0.032f);
    glBegin(GL_QUADS);
    glVertex3f(-0.84f, 0.0f, 0.12f);
    glVertex3f(-0.84f, ceilingY, 0.12f);
    glVertex3f(-0.84f, ceilingY, endZ);
    glVertex3f(-0.84f, 0.0f, endZ);
    glVertex3f(0.84f, 0.0f, 0.12f);
    glVertex3f(0.84f, 0.0f, endZ);
    glVertex3f(0.84f, ceilingY, endZ);
    glVertex3f(0.84f, ceilingY, 0.12f);
    glEnd();

    glLineWidth(1.0f);
    glBegin(GL_LINES);
    for (int i = 1; i < 12; ++i) {
        float z = 0.12f + (endZ - 0.12f) * (float)i / 12.0f;
        glColor3f(0.02f, 0.18f, 0.20f);
        glVertex3f(-0.84f, 0.04f, z);
        glVertex3f(0.84f, 0.04f, z);
        glVertex3f(-0.84f, ceilingY - 0.02f, z);
        glVertex3f(0.84f, ceilingY - 0.02f, z);
        glColor3f(0.0f, 0.10f, 0.13f);
        glVertex3f(-0.80f, 0.0f, z);
        glVertex3f(-0.80f, ceilingY, z);
        glVertex3f(0.80f, 0.0f, z);
        glVertex3f(0.80f, ceilingY, z);
    }
    glEnd();
}

void drawDoor(int index) {
    Door& door = doors[index];
    float sectorHalfWidth = kRoomRadius * tanf(kPi / (float)kDoorCount);

    glPushMatrix();
    drawDoorTransform(index);

    drawCorridor();

    glColor3f(0.012f, 0.035f, 0.042f);
    drawBox(-0.5f * (sectorHalfWidth + kDoorHalfWidth), 2.6f, 0.0f,
        sectorHalfWidth - kDoorHalfWidth, 5.2f, 0.24f);
    drawBox(0.5f * (sectorHalfWidth + kDoorHalfWidth), 2.6f, 0.0f,
        sectorHalfWidth - kDoorHalfWidth, 5.2f, 0.24f);

    glColor3f(0.055f, 0.16f, 0.17f);
    drawBox(-0.91f, 1.55f, -0.02f, 0.20f, 3.1f, 0.42f);
    drawBox(0.91f, 1.55f, -0.02f, 0.20f, 3.1f, 0.42f);
    drawBox(0.0f, 3.08f, -0.02f, 2.02f, 0.26f, 0.42f);
    glColor3f(0.52f, 0.035f, 0.025f);
    drawBox(0.0f, 3.34f, -0.25f, 1.72f, 0.22f, 0.12f);

    GLfloat pulse = 0.55f + 0.45f * sinf(realTime * 6.0f + (float)index);
    if (door.triggered && door.failed) {
        glColor3f(0.95f, 0.025f, 0.01f);
    } else {
        glColor3f(0.72f * pulse, 0.86f * pulse, 0.80f * pulse);
    }
    glPushMatrix();
    glTranslatef(0.60f, 3.28f, -0.315f);
    glScalef(-0.00145f, 0.00145f, 0.00145f);
    const char* label = "Secure Only";
    for (const char* character = label; *character; ++character) {
        glutStrokeCharacter(GLUT_STROKE_ROMAN, *character);
    }
    glPopMatrix();

    float panelY = 4.62f - 3.10f * door.closure;
    glColor3f(0.055f, 0.018f, 0.022f);
    drawBox(0.0f, panelY, -0.12f, 1.58f, 2.90f, 0.16f);
    glColor3f(0.46f, 0.035f, 0.025f);
    drawBox(-0.77f, panelY, -0.215f, 0.035f, 2.84f, 0.025f);
    drawBox(0.77f, panelY, -0.215f, 0.035f, 2.84f, 0.025f);
    glColor3f(0.13f, 0.055f, 0.035f);
    for (int stripe = 0; stripe < 7; ++stripe) {
        float y = panelY - 1.20f + (float)stripe * 0.40f;
        drawBox(0.0f, y, -0.215f, 1.42f, 0.025f, 0.02f);
    }

    glPopMatrix();
}

void drawRingDoors() {
    for (int i = 0; i < kDoorCount; ++i) {
        drawDoor(i);
    }
}

void drawCubeFaces() {
    const float h = kCubeHalfSize;
    const float y = kCubeCenterY;

    glBegin(GL_QUADS);
    glColor3f(0.015f, 0.055f, 0.070f);
    glVertex3f(-h, y - h, -h); glVertex3f(h, y - h, -h);
    glVertex3f(h, y + h, -h); glVertex3f(-h, y + h, -h);
    glColor3f(0.008f, 0.030f, 0.042f);
    glVertex3f(h, y - h, h); glVertex3f(-h, y - h, h);
    glVertex3f(-h, y + h, h); glVertex3f(h, y + h, h);
    glColor3f(0.020f, 0.075f, 0.085f);
    glVertex3f(-h, y - h, h); glVertex3f(-h, y - h, -h);
    glVertex3f(-h, y + h, -h); glVertex3f(-h, y + h, h);
    glColor3f(0.012f, 0.045f, 0.055f);
    glVertex3f(h, y - h, -h); glVertex3f(h, y - h, h);
    glVertex3f(h, y + h, h); glVertex3f(h, y + h, -h);
    glColor3f(0.035f, 0.085f, 0.085f);
    glVertex3f(-h, y + h, -h); glVertex3f(h, y + h, -h);
    glVertex3f(h, y + h, h); glVertex3f(-h, y + h, h);
    glColor3f(0.025f, 0.035f, 0.038f);
    glVertex3f(-h, y - h, h); glVertex3f(h, y - h, h);
    glVertex3f(h, y - h, -h); glVertex3f(-h, y - h, -h);
    glEnd();

    glColor3f(0.06f, 0.62f, 0.58f);
    glLineWidth(2.0f);
    glPushMatrix();
    glTranslatef(0.0f, y, 0.0f);
    glutWireCube(2.0f * h + 0.02f);
    glPopMatrix();
}

float strokeTextWidth(const char* text, float scale) {
    int width = 0;
    for (const char* character = text; *character; ++character) {
        width += glutStrokeWidth(GLUT_STROKE_ROMAN, *character);
    }
    return (float)width * scale;
}

void drawCenteredStrokeText(const char* text, float y, float scale) {
    glPushMatrix();
    glTranslatef(-strokeTextWidth(text, scale) * 0.5f, y, 0.0f);
    glScalef(scale, scale, scale);
    for (const char* character = text; *character; ++character) {
        glutStrokeCharacter(GLUT_STROKE_ROMAN, *character);
    }
    glPopMatrix();
}

void drawStrokeTextAt(const char* text, float x, float y, float scale) {
    glPushMatrix();
    glTranslatef(x, y, 0.0f);
    glScalef(scale, scale, scale);
    for (const char* character = text; *character; ++character) {
        glutStrokeCharacter(GLUT_STROKE_ROMAN, *character);
    }
    glPopMatrix();
}

void drawCubeLabels() {
    const float h = kCubeHalfSize + 0.025f;
    const float labelScale = 0.00175f;
    const float titleScale = 0.0040f;
    const float confidentialScale = 0.0012f;
    const float y = kCubeCenterY;

    glColor3f(0.82f, 0.64f, 0.25f);
    glPushMatrix();
    glTranslatef(0.0f, y, h);
    drawStrokeTextAt("QCOM CONFIDENTIAL", -1.58f, 1.48f, confidentialScale);
    glColor3f(0.12f, 0.95f, 0.85f);
    drawCenteredStrokeText("XPU", 0.20f, titleScale);
    glColor3f(1.0f, 0.22f, 0.08f);
    drawCenteredStrokeText("Watch Your ARPROT", -0.34f, labelScale);
    drawCenteredStrokeText("BITCH", -0.64f, labelScale);
    glPopMatrix();

    glColor3f(0.82f, 0.64f, 0.25f);
    glPushMatrix();
    glTranslatef(0.0f, y, -h);
    glRotatef(180.0f, 0.0f, 1.0f, 0.0f);
    drawStrokeTextAt("QCOM CONFIDENTIAL", -1.58f, 1.48f, confidentialScale);
    glColor3f(0.12f, 0.95f, 0.85f);
    drawCenteredStrokeText("XPU", 0.20f, titleScale);
    glColor3f(1.0f, 0.22f, 0.08f);
    drawCenteredStrokeText("Watch Your ARPROT", -0.34f, labelScale);
    drawCenteredStrokeText("BITCH", -0.64f, labelScale);
    glPopMatrix();

    glColor3f(0.82f, 0.64f, 0.25f);
    glPushMatrix();
    glTranslatef(h, y, 0.0f);
    glRotatef(90.0f, 0.0f, 1.0f, 0.0f);
    drawStrokeTextAt("QCOM CONFIDENTIAL", -1.58f, 1.48f, confidentialScale);
    glColor3f(0.12f, 0.95f, 0.85f);
    drawCenteredStrokeText("XPU", 0.20f, titleScale);
    glColor3f(1.0f, 0.22f, 0.08f);
    drawCenteredStrokeText("Watch Your ARPROT", -0.34f, labelScale);
    drawCenteredStrokeText("BITCH", -0.64f, labelScale);
    glPopMatrix();

    glColor3f(0.82f, 0.64f, 0.25f);
    glPushMatrix();
    glTranslatef(-h, y, 0.0f);
    glRotatef(-90.0f, 0.0f, 1.0f, 0.0f);
    drawStrokeTextAt("QCOM CONFIDENTIAL", -1.58f, 1.48f, confidentialScale);
    glColor3f(0.12f, 0.95f, 0.85f);
    drawCenteredStrokeText("XPU", 0.20f, titleScale);
    glColor3f(1.0f, 0.22f, 0.08f);
    drawCenteredStrokeText("Watch Your ARPROT", -0.34f, labelScale);
    drawCenteredStrokeText("BITCH", -0.64f, labelScale);
    glPopMatrix();
}

void drawCables() {
    glLineWidth(1.2f);
    for (int i = 0; i < kCableCount; ++i) {
        const Cable& cable = cables[i];
        switch (cable.color) {
            case 0: glColor3f(0.02f, 0.72f, 0.78f); break;
            case 1: glColor3f(0.78f, 0.12f, 0.045f); break;
            default: glColor3f(0.68f, 0.48f, 0.08f); break;
        }

        float dx = cable.endX - cable.startX;
        float dz = cable.endZ - cable.startZ;
        float length = sqrtf(dx * dx + dz * dz);
        float perpendicularX = length > 0.001f ? -dz / length : 0.0f;
        float perpendicularZ = length > 0.001f ? dx / length : 0.0f;

        glBegin(GL_LINE_STRIP);
        for (int point = 0; point <= 12; ++point) {
            float t = (float)point / 12.0f;
            float arc = sinf(kPi * t);
            glVertex3f(
                cable.startX + dx * t + perpendicularX * cable.bend * arc,
                cable.startY + (cable.endY - cable.startY) * t + cable.arc * arc,
                cable.startZ + dz * t + perpendicularZ * cable.bend * arc);
        }
        glEnd();
    }
    glLineWidth(1.0f);
}

void updateDoors(float deltaTime) {
    for (int i = 0; i < kDoorCount; ++i) {
        float angle = 2.0f * kPi * (float)i / (float)kDoorCount;
        float radialX = cosf(angle);
        float radialZ = sinf(angle);
        float tangentX = sinf(angle);
        float tangentZ = -cosf(angle);
        float radial = playerX * radialX + playerZ * radialZ;
        float tangent = playerX * tangentX + playerZ * tangentZ;
        bool approaching = radial > kRoomRadius - 2.8f &&
            radial < kRoomRadius + 0.4f &&
            fabsf(tangent) < kDoorHalfWidth + 0.55f;

        if (approaching && !doors[i].triggered) {
            doors[i].triggered = true;
            doors[i].failed = rand() % 100 < 22;
        } else if (!approaching && radial < kRoomRadius - 3.2f) {
            doors[i].triggered = false;
            doors[i].failed = false;
        }

        float targetClosure = doors[i].triggered && !doors[i].failed ? 1.0f : 0.0f;
        float step = deltaTime * (targetClosure > doors[i].closure ? 3.5f : 2.0f);
        if (doors[i].closure < targetClosure) {
            doors[i].closure = fminf(doors[i].closure + step, targetClosure);
        } else {
            doors[i].closure = fmaxf(doors[i].closure - step, targetClosure);
        }
    }
}

bool blockedByDoor(float x, float z) {
    float angle = atan2f(z, x);
    if (angle < 0.0f) {
        angle += 2.0f * kPi;
    }
    float sectorAngle = 2.0f * kPi / (float)kDoorCount;
    int index = (int)floorf((angle + sectorAngle * 0.5f) / sectorAngle) % kDoorCount;
    float doorAngle = sectorAngle * (float)index;
    float radial = x * cosf(doorAngle) + z * sinf(doorAngle);
    float tangent = x * sinf(doorAngle) - z * cosf(doorAngle);
    if (fabsf(radial - kRoomRadius) >= 0.22f) {
        return false;
    }
    return fabsf(tangent) >= kDoorHalfWidth || doors[index].closure > 0.35f;
}

void checkEscape() {
    for (int i = 0; i < kDoorCount; ++i) {
        float angle = 2.0f * kPi * (float)i / (float)kDoorCount;
        float radial = playerX * cosf(angle) + playerZ * sinf(angle);
        float tangent = playerX * sinf(angle) - playerZ * cosf(angle);
        if (doors[i].triggered && doors[i].failed &&
            radial > kRoomRadius + 0.75f &&
            fabsf(tangent) < kDoorHalfWidth) {
            fprintf(stderr, "SECURE ONLY breach: unstable door %d was crossed.\n", i + 1);
            fflush(stderr);
            exit(0);
        }
    }
}

void display() {
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    float quake = 0.0f;
    int now = (int)(realTime * 1000.0f);
    if (now >= quakeStartMs && now < quakeEndMs) {
        float progress = (float)(now - quakeStartMs) / (float)(quakeEndMs - quakeStartMs);
        quake = sinf(kPi * progress);
    }
    float shakeX = quake * 0.11f * sinf(realTime * 79.0f);
    float shakeY = quake * 0.08f * sinf(realTime * 91.0f);
    float shakeZ = quake * 0.10f * cosf(realTime * 83.0f);
    float shakenYaw = yaw + quake * 0.025f * sinf(realTime * 67.0f);

    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    gluPerspective(92.0, windowWidth / windowHeight, 0.08, 80.0);

    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    gluLookAt(
        playerX + shakeX, 1.65f + shakeY, playerZ + shakeZ,
        playerX + shakeX + sinf(shakenYaw), 1.55f + shakeY, playerZ + shakeZ + cosf(shakenYaw),
        0.0f, 1.0f, 0.0f);

    drawFloor();
    drawCeiling();
    drawRingDoors();
    drawCubeFaces();
    drawCables();
    drawCubeLabels();
    drawVerticalBolts();
    glutSwapBuffers();
}

void idle() {
    int now = glutGet(GLUT_ELAPSED_TIME);
    float deltaTime = lastUpdateMs == 0 ? 0.016f : (float)(now - lastUpdateMs) * 0.001f;
    lastUpdateMs = now;
    deltaTime = fminf(deltaTime, 0.05f);
    realTime = (float)now * 0.001f;
    updateEffects(now);

    float yawDifference = atan2f(sinf(targetYaw - yaw), cosf(targetYaw - yaw));
    yaw += yawDifference * (1.0f - expf(-deltaTime * 14.0f));

    updateDoors(deltaTime);

    float dx = targetX - playerX;
    float dz = targetZ - playerZ;
    float distance = sqrtf(dx * dx + dz * dz);
    if (distance > 0.001f) {
        float movement = fminf(distance, deltaTime * 4.2f);
        float nextX = playerX + dx / distance * movement;
        float nextZ = playerZ + dz / distance * movement;
        float cubeRadius = sqrtf(2.0f) * kCubeHalfSize + 0.28f;

        if (sqrtf(nextX * nextX + nextZ * nextZ) > cubeRadius &&
            !blockedByDoor(nextX, nextZ)) {
            playerX = nextX;
            playerZ = nextZ;
            checkEscape();
            updateDoors(deltaTime);
        } else {
            targetX = playerX;
            targetZ = playerZ;
        }
    }

    glutPostRedisplay();
}

void special(int key, int, int) {
    if (key == GLUT_KEY_LEFT) {
        targetYaw -= 0.08f;
    } else if (key == GLUT_KEY_RIGHT) {
        targetYaw += 0.08f;
    } else if (key == GLUT_KEY_UP) {
        targetX += sinf(targetYaw) * 0.12f;
        targetZ += cosf(targetYaw) * 0.12f;
    } else if (key == GLUT_KEY_DOWN) {
        targetX -= sinf(targetYaw) * 0.12f;
        targetZ -= cosf(targetYaw) * 0.12f;
    }
}

void reshape(int width, int height) {
    windowWidth = (float)width;
    windowHeight = (float)(height > 0 ? height : 1);
    glViewport(0, 0, width, height);
}

int main(int argc, char** argv) {
    glutInit(&argc, argv);
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGBA | GLUT_DEPTH);
    glutInitWindowSize(1000, 700);
    glutCreateWindow("MSM8960 XPU - Secure Only");

    srand((unsigned int)time(NULL));
    for (int i = 0; i < kDoorCount; ++i) {
        doors[i].closure = 0.0f;
        doors[i].triggered = false;
        doors[i].failed = false;
    }
    initializeCables();

    int now = glutGet(GLUT_ELAPSED_TIME);
    floorBolt.nextMs = now + 800 + rand() % 1600;
    ceilingBolt.nextMs = now + 1500 + rand() % 2200;
    for (int i = 0; i < kVerticalBoltCount; ++i) {
        verticalBolts[i].nextMs = now + rand() % 900;
    }
    nextQuakeMs = now + 2500 + rand() % 4000;

    glClearColor(0.002f, 0.004f, 0.008f, 1.0f);
    glEnable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);

    glutDisplayFunc(display);
    glutReshapeFunc(reshape);
    glutIdleFunc(idle);
    glutSpecialFunc(special);
    glutMainLoop();
    return 0;
}
