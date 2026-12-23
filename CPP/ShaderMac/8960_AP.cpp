#include <GLUT/glut.h>
#include <OpenGL/gl.h>
#include <OpenGL/glu.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static const float kPi = 3.14159265f;
static const int kRegisterCount = 16;
static const int kBoltSegments = 18;
static const int kBranchCount = 3;
static const int kBranchSegments = 6;
static const float kCeilingHeight = 5.0f;
static const int kDoorsPerFrontBackWall = 4;
static const int kDoorsPerOuterWall = 8;
static const int kDoorsPerCore = 16;
static const float kDoorHalfWidth = 0.82f;

struct Bolt {
    float x[kBoltSegments + 1];
    float y[kBoltSegments + 1];
    float z[kBoltSegments + 1];
    float branchX[kBranchCount][kBranchSegments + 1];
    float branchY[kBranchCount][kBranchSegments + 1];
    float branchZ[kBranchCount][kBranchSegments + 1];
    int branchStart[kBranchCount];
    int startMs;
    int endMs;
    int nextMs;
};

struct Color {
    float r;
    float g;
    float b;
};

struct RegisterCube {
    float x;
    float y;
    float z;
    float phase;
    float amplitude;
    float speed;
};

struct Door {
    float closure;
    float x;
    float z;
    int wall;
    bool triggered;
    bool failed;
};

static Bolt bolts[3];
static RegisterCube registers[2][kRegisterCount];
static Door doors[2][kDoorsPerCore];
static Color ceilingBlue[2];
static Color ceilingGreen[2];
static float playerX = -6.0f;
static float playerZ = 0.0f;
static float targetX = playerX;
static float targetZ = playerZ;
static float yaw = 1.57079633f;
static float targetYaw = 1.57079633f;
static float windowWidth = 1000.0f;
static float windowHeight = 700.0f;
static float sceneTime = 0.0f;
static int lastUpdateMs = 0;
static int quakeStartMs = 0;
static int quakeEndMs = 0;
static int nextQuakeMs = 0;

float randomRange(float minimum, float maximum) {
    return minimum + (maximum - minimum) * (float)rand() / (float)RAND_MAX;
}

Color randomColor(float r0, float r1, float g0, float g1, float b0, float b1) {
    Color color = {randomRange(r0, r1), randomRange(g0, g1), randomRange(b0, b1)};
    return color;
}

void drawBox(float x, float y, float z, float sizeX, float sizeY, float sizeZ) {
    glPushMatrix();
    glTranslatef(x, y, z);
    glScalef(sizeX, sizeY, sizeZ);
    glutSolidCube(1.0f);
    glPopMatrix();
}

void drawTranslucentBox(float x, float y, float z, float size, float r, float g, float b, float alpha) {
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glColor4f(r, g, b, alpha);
    drawBox(x, y, z, size, size, size);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

void drawTextCentered(const char* text, float x, float y, float z, float scale) {
    int width = 0;
    for (const char* c = text; *c; ++c) {
        width += glutStrokeWidth(GLUT_STROKE_ROMAN, *c);
    }

    glPushMatrix();
    glTranslatef(x - (float)width * scale * 0.5f, y, z);
    glScalef(scale, scale, scale);
    for (const char* c = text; *c; ++c) {
        glutStrokeCharacter(GLUT_STROKE_ROMAN, *c);
    }
    glPopMatrix();
}

float doorOffset(int wall, int slot) {
    static const float frontBackOffsets[kDoorsPerFrontBackWall] = {-3.9f, -1.3f, 1.3f, 3.9f};
    static const float outerWallOffsets[kDoorsPerOuterWall] = {-7.0f, -5.0f, -3.0f, -1.0f, 1.0f, 3.0f, 5.0f, 7.0f};
    return wall < 2 ? frontBackOffsets[slot] : outerWallOffsets[slot];
}

void initializeDoors() {
    for (int core = 0; core < 2; ++core) {
        float centerX = core == 0 ? -6.0f : 6.0f;
        int doorIndex = 0;
        for (int wall = 0; wall < 3; ++wall) {
            int count = wall < 2 ? kDoorsPerFrontBackWall : kDoorsPerOuterWall;
            for (int slot = 0; slot < count; ++slot) {
                Door& door = doors[core][doorIndex++];
                float offset = doorOffset(wall, slot);
                door.closure = 0.0f;
                door.triggered = false;
                door.failed = false;
                door.wall = wall;
                if (wall < 2) {
                    door.x = centerX + offset;
                    door.z = wall == 0 ? -8.0f : 8.0f;
                } else {
                    door.x = centerX + (core == 0 ? -5.2f : 5.2f);
                    door.z = offset;
                }
            }
        }
    }
}

void drawWallSegment(int coreIndex, int wall, float start, float end) {
    if (end <= start) {
        return;
    }
    float centerX = coreIndex == 0 ? -6.0f : 6.0f;
    float middle = (start + end) * 0.5f;
    float length = end - start;
    if (wall < 2) {
        float z = wall == 0 ? -8.0f : 8.0f;
        drawBox(centerX + middle, 2.35f, z, length, 4.7f, 0.24f);
    } else {
        float x = centerX + (coreIndex == 0 ? -5.2f : 5.2f);
        drawBox(x, 2.35f, middle, 0.24f, 4.7f, length);
    }
}

void drawRoomWall(int coreIndex, int wall) {
    const float minimum = wall < 2 ? -5.2f : -8.0f;
    const float maximum = wall < 2 ? 5.2f : 8.0f;
    const int doorCount = wall < 2 ? kDoorsPerFrontBackWall : kDoorsPerOuterWall;
    const int doorStart = wall < 2 ? wall * kDoorsPerFrontBackWall : 2 * kDoorsPerFrontBackWall;
    float cursor = minimum;

    glColor3f(0.018f, 0.15f, 0.18f);
    for (int slot = 0; slot < doorCount; ++slot) {
        float center = doorOffset(wall, slot);
        float openingStart = center - kDoorHalfWidth;
        float openingEnd = center + kDoorHalfWidth;
        drawWallSegment(coreIndex, wall, cursor, openingStart);
        cursor = openingEnd;
    }
    drawWallSegment(coreIndex, wall, cursor, maximum);

    for (int slot = 0; slot < doorCount; ++slot) {
        Door& door = doors[coreIndex][doorStart + slot];
        const float frameDepth = 0.42f;
        float panelY = 4.62f - 3.10f * door.closure;
        float side = wall == 0 ? 1.0f : -1.0f;
        float closed = fmaxf(0.0f, fminf(door.closure, 1.0f));
        float red = door.triggered && door.failed ? 1.0f : 0.42f + 0.54f * closed;
        float panelRed = 0.16f + 0.66f * closed;

        if (wall < 2) {
            float faceZ = door.z + side * 0.02f;
            glColor3f(0.055f, 0.16f, 0.17f);
            drawBox(door.x - 0.91f, 1.55f, faceZ, 0.20f, 3.1f, frameDepth);
            drawBox(door.x + 0.91f, 1.55f, faceZ, 0.20f, 3.1f, frameDepth);
            glColor3f(0.52f, 0.035f, 0.025f);
            drawBox(door.x, 3.22f, faceZ, 2.02f, 0.26f, frameDepth);
            glColor3f(red, 0.035f, 0.025f);
            drawBox(door.x, 3.42f, faceZ + side * 0.20f, 1.72f, 0.16f, 0.10f);
            glColor3f(panelRed, 0.006f, 0.018f);
            drawBox(door.x, panelY, door.z + side * 0.11f, 1.58f, 2.90f, 0.16f);
            glColor3f(red, 0.035f, 0.025f);
            drawBox(door.x - 0.77f, panelY, door.z + side * 0.21f, 0.035f, 2.84f, 0.025f);
            drawBox(door.x + 0.77f, panelY, door.z + side * 0.21f, 0.035f, 2.84f, 0.025f);
        } else {
            float inward = coreIndex == 0 ? 1.0f : -1.0f;
            float faceX = door.x + inward * 0.02f;
            glColor3f(0.055f, 0.16f, 0.17f);
            drawBox(faceX, 1.55f, door.z - 0.91f, frameDepth, 3.1f, 0.20f);
            drawBox(faceX, 1.55f, door.z + 0.91f, frameDepth, 3.1f, 0.20f);
            glColor3f(0.52f, 0.035f, 0.025f);
            drawBox(faceX, 3.22f, door.z, frameDepth, 0.26f, 2.02f);
            glColor3f(red, 0.035f, 0.025f);
            drawBox(faceX - inward * 0.20f, 3.42f, door.z, 0.10f, 0.16f, 1.72f);
            glColor3f(panelRed, 0.006f, 0.018f);
            drawBox(door.x + inward * 0.11f, panelY, door.z, 0.16f, 2.90f, 1.58f);
            glColor3f(red, 0.035f, 0.025f);
            drawBox(door.x + inward * 0.21f, panelY, door.z - 0.77f, 0.025f, 2.84f, 0.035f);
            drawBox(door.x + inward * 0.21f, panelY, door.z + 0.77f, 0.025f, 2.84f, 0.035f);
        }
    }
}

void drawCubeFaceLabel(const char* label, float x, float y, float z, float size, int face, float scale) {
    glPushMatrix();
    switch (face) {
        case 0:
            glTranslatef(x, y, z + size * 0.51f);
            break;
        case 1:
            glTranslatef(x, y, z - size * 0.51f);
            glRotatef(180.0f, 0.0f, 1.0f, 0.0f);
            break;
        case 2:
            glTranslatef(x + size * 0.51f, y, z);
            glRotatef(90.0f, 0.0f, 1.0f, 0.0f);
            break;
        case 3:
            glTranslatef(x - size * 0.51f, y, z);
            glRotatef(-90.0f, 0.0f, 1.0f, 0.0f);
            break;
        case 4:
            glTranslatef(x, y + size * 0.51f, z);
            glRotatef(-90.0f, 1.0f, 0.0f, 0.0f);
            break;
        default:
            glTranslatef(x, y - size * 0.51f, z);
            glRotatef(90.0f, 1.0f, 0.0f, 0.0f);
            break;
    }
    glColor3f(0.82f, 0.92f, 0.91f);
    drawTextCentered(label, 0.0f, -0.10f, 0.0f, scale);
    glPopMatrix();
}

void drawRegisterCube(int index, int coreIndex) {
    const float size = 0.90f;
    const RegisterCube& reg = registers[coreIndex][index];
    float y = reg.y + sinf(sceneTime * reg.speed + reg.phase) * reg.amplitude;
    float x = reg.x;
    float registerZ = reg.z;
    float pulse = 0.88f + 0.12f * sinf(sceneTime * 2.4f + (float)index * 0.37f);

    if (coreIndex == 0) {
        drawTranslucentBox(x, y, registerZ, size, 0.025f * pulse, 0.24f * pulse, 0.30f * pulse, 0.42f);
    } else {
        drawTranslucentBox(x, y, registerZ, size, 0.12f * pulse, 0.22f * pulse, 0.30f * pulse, 0.42f);
    }

    glColor3f(0.07f, 0.85f, 0.78f);
    glLineWidth(1.4f);
    glPushMatrix();
    glTranslatef(x, y, registerZ);
    glutWireCube(size + 0.018f);
    glPopMatrix();

    char label[8];
    snprintf(label, sizeof(label), "R%d", index);
    for (int face = 0; face < 6; ++face) {
        drawCubeFaceLabel(label, x, y, registerZ, size, face, 0.0027f);
    }
}

void drawStatusCube(const char* label, float x, float y, float z, float pulse) {
    const float size = 1.48f;
    drawTranslucentBox(x, y, z, size, 0.36f * pulse, 0.035f * pulse, 0.055f * pulse, 0.38f);

    glColor3f(1.0f, 0.12f, 0.16f);
    glLineWidth(2.0f);
    glPushMatrix();
    glTranslatef(x, y, z);
    glutWireCube(size + 0.025f);
    glPopMatrix();
    for (int face = 0; face < 6; ++face) {
        drawCubeFaceLabel(label, x, y, z, size, face, 0.00165f);
    }
}

void drawCoreRoom(float centerX, const char* label, bool coreZero) {
    const float halfWidth = 5.2f;
    const float frontZ = -8.0f;
    const float backZ = 8.0f;
    float left = centerX - halfWidth;
    float right = centerX + halfWidth;
    Color trim = coreZero ? Color{0.02f, 0.40f, 0.48f} : Color{0.12f, 0.30f, 0.48f};

    for (int wall = 0; wall < 3; ++wall) {
        drawRoomWall(coreZero ? 0 : 1, wall);
    }

    glColor3f(trim.r, trim.g, trim.b);
    glLineWidth(2.0f);
    glBegin(GL_LINE_LOOP);
    glVertex3f(left + 0.14f, 0.06f, frontZ + 0.15f);
    glVertex3f(right - 0.14f, 0.06f, frontZ + 0.15f);
    glVertex3f(right - 0.14f, 0.06f, backZ - 0.15f);
    glVertex3f(left + 0.14f, 0.06f, backZ - 0.15f);
    glEnd();

    glColor3f(trim.r * 1.3f, trim.g * 1.3f, trim.b * 1.3f);
    drawTextCentered(label, centerX, 4.1f, frontZ + 0.22f, 0.006f);

    for (int i = 0; i < kRegisterCount; ++i) {
        drawRegisterCube(i, coreZero ? 0 : 1);
    }
}

void updateDoors(float deltaTime) {
    for (int core = 0; core < 2; ++core) {
        for (int i = 0; i < kDoorsPerCore; ++i) {
            Door& door = doors[core][i];
            float dx = playerX - door.x;
            float dz = playerZ - door.z;
            float distance = sqrtf(dx * dx + dz * dz);
            if (distance < 2.55f && !door.triggered) {
                door.triggered = true;
                door.failed = rand() % 100 < 22;
            } else if (distance > 4.2f) {
                door.triggered = false;
                door.failed = false;
            }

            float targetClosure = door.triggered && !door.failed ? 1.0f : 0.0f;
            float speed = targetClosure > door.closure ? 3.5f : 2.0f;
            float step = deltaTime * speed;
            if (door.closure < targetClosure) {
                door.closure = fminf(door.closure + step, targetClosure);
            } else {
                door.closure = fmaxf(door.closure - step, targetClosure);
            }
        }
    }
}

void drawCoreDivider() {
    const float openingHalfWidth = 1.50f;
    glColor3f(0.018f, 0.15f, 0.18f);
    drawBox(0.0f, 2.35f, -(8.0f + openingHalfWidth) * 0.5f,
        0.24f, 4.7f, 8.0f - openingHalfWidth);
    drawBox(0.0f, 2.35f, (8.0f + openingHalfWidth) * 0.5f,
        0.24f, 4.7f, 8.0f - openingHalfWidth);

    glColor3f(0.035f, 0.48f, 0.52f);
    drawBox(0.0f, 2.25f, -openingHalfWidth, 0.34f, 4.5f, 0.18f);
    drawBox(0.0f, 2.25f, openingHalfWidth, 0.34f, 4.5f, 0.18f);
    drawBox(0.0f, 4.55f, 0.0f, 0.34f, 0.22f, openingHalfWidth * 2.0f);
}

void initializeRegisters() {
    for (int core = 0; core < 2; ++core) {
        float centerX = core == 0 ? -6.0f : 6.0f;
        for (int index = 0; index < kRegisterCount; ++index) {
            RegisterCube& reg = registers[core][index];
            int column = index % 4;
            int row = index / 4;
            static const float rowOffsets[4] = {-4.5f, -2.25f, 2.25f, 4.5f};
            reg.x = centerX + ((float)column - 1.5f) * 2.05f + randomRange(-0.38f, 0.38f);
            reg.z = rowOffsets[row] + randomRange(-0.35f, 0.35f);
            reg.y = randomRange(1.55f, 3.45f);
            reg.phase = randomRange(0.0f, 2.0f * kPi);
            reg.amplitude = randomRange(0.12f, 0.34f);
            reg.speed = randomRange(0.65f, 1.65f);
        }
    }
}

float waterWave(float x, float z) {
    return 0.22f * sinf(x * 0.48f + sceneTime * 1.35f) +
        0.16f * cosf(z * 0.62f - sceneTime * 1.1f) +
        0.11f * sinf((x + z) * 0.82f + sceneTime * 2.0f);
}

void drawArena() {
    const float floorY = 0.02f;
    const int steps = 72;
    const float extentX = 11.4f;
    const float extentZ = 8.2f;

    for (int zIndex = 0; zIndex < steps; ++zIndex) {
        float z0 = -extentZ + 2.0f * extentZ * (float)zIndex / (float)steps;
        float z1 = -extentZ + 2.0f * extentZ * (float)(zIndex + 1) / (float)steps;
        glBegin(GL_QUAD_STRIP);
        for (int xIndex = 0; xIndex <= steps; ++xIndex) {
            float x = -extentX + 2.0f * extentX * (float)xIndex / (float)steps;
            float wave0 = waterWave(x, z0);
            float wave1 = waterWave(x, z1);
            float shimmer = 0.5f + 0.5f * sinf(x * 1.9f + z0 * 1.3f + sceneTime * 3.0f);
            float crest = fmaxf(0.0f, wave0 - 0.20f) * 1.1f;
            glColor3f(0.18f + shimmer * 0.08f + crest * 0.48f,
                0.006f + shimmer * 0.006f + crest * 0.012f,
                0.018f + shimmer * 0.014f + crest * 0.025f);
            glVertex3f(x, floorY + wave0, z0);
            crest = fmaxf(0.0f, wave1 - 0.20f) * 1.1f;
            glColor3f(0.18f + shimmer * 0.08f + crest * 0.48f,
                0.006f + shimmer * 0.006f + crest * 0.012f,
                0.018f + shimmer * 0.014f + crest * 0.025f);
            glVertex3f(x, floorY + wave1, z1);
        }
        glEnd();
    }

    glColor3f(0.54f, 0.025f, 0.045f);
    glLineWidth(1.0f);
    glBegin(GL_LINES);
    for (int i = 0; i <= 24; ++i) {
        float xLine = -extentX + 2.0f * extentX * (float)i / 24.0f;
        float zLine = -extentZ + 2.0f * extentZ * (float)i / 24.0f;
        glVertex3f(xLine, floorY + waterWave(xLine, -extentZ) + 0.025f, -extentZ);
        glVertex3f(xLine, floorY + waterWave(xLine, extentZ) + 0.025f, extentZ);
        glVertex3f(-extentX, floorY + waterWave(-extentX, zLine) + 0.025f, zLine);
        glVertex3f(extentX, floorY + waterWave(extentX, zLine) + 0.025f, zLine);
    }
    glEnd();
}

void drawInteriorCeiling() {
    const float left = -11.4f;
    const float right = 11.4f;
    const float front = -8.2f;
    const float back = 8.2f;
    const int columns = 32;
    const int rows = 24;
    float drift = 0.5f + 0.5f * sinf(sceneTime * 0.17f);

    glBegin(GL_QUADS);
    for (int row = 0; row < rows; ++row) {
        float z0 = front + (back - front) * (float)row / (float)rows;
        float z1 = front + (back - front) * (float)(row + 1) / (float)rows;
        for (int column = 0; column < columns; ++column) {
            float x0 = left + (right - left) * (float)column / (float)columns;
            float x1 = left + (right - left) * (float)(column + 1) / (float)columns;
            float blend = (float)column / (float)(columns - 1);
            blend = 0.76f * blend + 0.24f * drift;
            float pulse = 0.88f + 0.12f * sinf((float)column * 0.7f + (float)row * 0.4f + sceneTime);
            Color color = {
                (ceilingBlue[0].r * (1.0f - drift) + ceilingBlue[1].r * drift) * (1.0f - blend) +
                    (ceilingGreen[0].r * (1.0f - drift) + ceilingGreen[1].r * drift) * blend,
                (ceilingBlue[0].g * (1.0f - drift) + ceilingBlue[1].g * drift) * (1.0f - blend) +
                    (ceilingGreen[0].g * (1.0f - drift) + ceilingGreen[1].g * drift) * blend,
                (ceilingBlue[0].b * (1.0f - drift) + ceilingBlue[1].b * drift) * (1.0f - blend) +
                    (ceilingGreen[0].b * (1.0f - drift) + ceilingGreen[1].b * drift) * blend
            };
            glColor3f(color.r * pulse, color.g * pulse, color.b * pulse);
            glVertex3f(x0, kCeilingHeight, z0);
            glVertex3f(x1, kCeilingHeight, z0);
            glVertex3f(x1, kCeilingHeight, z1);
            glVertex3f(x0, kCeilingHeight, z1);
        }
    }
    glEnd();

    glColor3f(0.025f, 0.18f, 0.24f);
    glLineWidth(1.0f);
    glBegin(GL_LINES);
    for (int i = 0; i <= columns; i += 2) {
        float x = left + (right - left) * (float)i / (float)columns;
        glVertex3f(x, kCeilingHeight - 0.015f, front);
        glVertex3f(x, kCeilingHeight - 0.015f, back);
    }
    glEnd();
}

void createBolt(Bolt& bolt, int now) {
    float x = randomRange(-10.2f, 10.2f);
    float z = randomRange(-7.0f, 7.0f);
    float dx = randomRange(-3.2f, 3.2f);
    float dz = randomRange(-3.0f, 3.0f);

    for (int i = 0; i <= kBoltSegments; ++i) {
        float t = (float)i / (float)kBoltSegments;
        float jag = randomRange(-0.9f, 0.9f) * sinf(kPi * t);
        bolt.x[i] = x + dx * t + jag;
        bolt.y[i] = kCeilingHeight - 0.08f - t * (kCeilingHeight - 0.12f);
        bolt.z[i] = z + dz * t + jag * 0.45f;
    }
    for (int branch = 0; branch < kBranchCount; ++branch) {
        int origin = 3 + rand() % (kBoltSegments - 5);
        bolt.branchStart[branch] = origin;
        float branchX = randomRange(-1.5f, 1.5f);
        float branchZ = randomRange(-1.5f, 1.5f);
        for (int i = 0; i <= kBranchSegments; ++i) {
            float t = (float)i / (float)kBranchSegments;
            float jag = randomRange(-0.18f, 0.18f) * sinf(kPi * t);
            bolt.branchX[branch][i] = bolt.x[origin] + branchX * t + jag;
            bolt.branchY[branch][i] = bolt.y[origin] - 1.1f * t;
            bolt.branchZ[branch][i] = bolt.z[origin] + branchZ * t - jag;
        }
    }
    bolt.startMs = now;
    bolt.endMs = now + 180 + rand() % 260;
}

void drawBolt(const Bolt& bolt, int now) {
    if (now < bolt.startMs || now >= bolt.endMs) {
        return;
    }
    float age = (float)(now - bolt.startMs) / (float)(bolt.endMs - bolt.startMs);
    float front = fminf(age * 3.0f, 1.0f);
    float fade = 1.0f - age * 0.45f;
    int visible = (int)(front * (float)kBoltSegments);

    glLineWidth(9.0f);
    glColor4f(0.35f, 0.88f, 1.0f, 0.13f * fade);
    glBegin(GL_LINE_STRIP);
    for (int i = 0; i <= visible; ++i) {
        glVertex3f(bolt.x[i], bolt.y[i], bolt.z[i]);
    }
    glEnd();
    glLineWidth(2.4f);
    glColor4f(0.88f, 0.98f, 1.0f, 0.95f * fade);
    glBegin(GL_LINE_STRIP);
    for (int i = 0; i <= visible; ++i) {
        glVertex3f(bolt.x[i], bolt.y[i], bolt.z[i]);
    }
    glEnd();

    for (int branch = 0; branch < kBranchCount; ++branch) {
        float branchProgress = (float)bolt.branchStart[branch] / (float)kBoltSegments;
        int branchVisible = (int)(fmaxf(0.0f, fminf(1.0f, (front - branchProgress) * 2.4f)) *
            (float)kBranchSegments);
        glBegin(GL_LINE_STRIP);
        for (int i = 0; i <= branchVisible; ++i) {
            glVertex3f(bolt.branchX[branch][i], bolt.branchY[branch][i], bolt.branchZ[branch][i]);
        }
        glEnd();
    }
    glLineWidth(1.0f);
}

void updateEvents(int now) {
    for (int i = 0; i < 3; ++i) {
        if (now >= bolts[i].nextMs) {
            createBolt(bolts[i], now);
            bolts[i].nextMs = bolts[i].endMs + 500 + rand() % 1800;
        }
    }
    if (now >= nextQuakeMs) {
        quakeStartMs = now;
        quakeEndMs = now + 280 + rand() % 700;
        nextQuakeMs = quakeEndMs + 2800 + rand() % 6500;
    }
}

void display() {
    int now = glutGet(GLUT_ELAPSED_TIME);
    float quake = 0.0f;
    if (now >= quakeStartMs && now < quakeEndMs) {
        float progress = (float)(now - quakeStartMs) / (float)(quakeEndMs - quakeStartMs);
        quake = sinf(kPi * progress);
    }

    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    gluPerspective(78.0, windowWidth / windowHeight, 0.08, 100.0);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();

    float shakeX = quake * 0.10f * sinf(sceneTime * 73.0f);
    float shakeY = quake * 0.07f * cosf(sceneTime * 89.0f);
    float shakeZ = quake * 0.09f * sinf(sceneTime * 81.0f);
    float shakenYaw = yaw + quake * 0.025f * sinf(sceneTime * 67.0f);
    gluLookAt(
        playerX + shakeX, 1.72f + shakeY, playerZ + shakeZ,
        playerX + shakeX + sinf(shakenYaw), 1.68f + shakeY, playerZ + shakeZ + cosf(shakenYaw),
        0.0f, 1.0f, 0.0f);

    glDisable(GL_CULL_FACE);
    drawArena();
    drawCoreRoom(-6.0f, "CORE 0", true);
    drawCoreRoom(6.0f, "CORE 1", false);
    drawCoreDivider();
    drawInteriorCeiling();
    glColor3f(0.09f, 0.92f, 0.84f);
    for (int core = 0; core < 2; ++core) {
        float centerX = core == 0 ? -6.0f : 6.0f;
        drawStatusCube("CPSR", centerX, 2.0f + 0.18f * sinf(sceneTime * 1.5f + core), -6.5f,
            0.82f + 0.18f * sinf(sceneTime * 2.0f));
        drawStatusCube("SPSR", centerX, 2.2f + 0.22f * sinf(sceneTime * 1.3f + 1.0f + core), 0.0f,
            0.78f + 0.22f * sinf(sceneTime * 2.5f + 1.0f));
        drawStatusCube("APSR", centerX, 2.6f + 0.20f * sinf(sceneTime * 1.7f + 2.0f + core), 6.5f,
            0.80f + 0.20f * sinf(sceneTime * 1.7f + 2.0f));
    }

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    glDepthMask(GL_FALSE);
    for (int i = 0; i < 3; ++i) {
        drawBolt(bolts[i], now);
    }
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glutSwapBuffers();
}

void update(int) {
    int now = glutGet(GLUT_ELAPSED_TIME);
    float deltaTime = lastUpdateMs == 0 ? 0.016f : (float)(now - lastUpdateMs) * 0.001f;
    lastUpdateMs = now;
    deltaTime = fminf(deltaTime, 0.05f);
    sceneTime = (float)now * 0.001f;
    updateDoors(deltaTime);

    float yawDifference = atan2f(sinf(targetYaw - yaw), cosf(targetYaw - yaw));
    yaw += yawDifference * (1.0f - expf(-deltaTime * 12.0f));
    float moveBlend = 1.0f - expf(-deltaTime * 10.0f);
    playerX += (targetX - playerX) * moveBlend;
    playerZ += (targetZ - playerZ) * moveBlend;

    updateEvents(now);
    glutPostRedisplay();
    glutTimerFunc(16, update, 0);
}

void special(int key, int, int) {
    if (key == GLUT_KEY_LEFT) {
        targetYaw -= 0.10f;
    } else if (key == GLUT_KEY_RIGHT) {
        targetYaw += 0.10f;
    } else if (key == GLUT_KEY_UP) {
        float nextX = targetX + sinf(targetYaw) * 0.32f;
        float nextZ = targetZ + cosf(targetYaw) * 0.32f;
        nextX = fmaxf(-10.6f, fminf(10.6f, nextX));
        nextZ = fmaxf(-7.3f, fminf(7.3f, nextZ));
        if (((targetX < 0.0f && nextX >= 0.0f) || (targetX > 0.0f && nextX <= 0.0f)) &&
            fabsf(nextZ) > 1.25f) {
            nextX = targetX < 0.0f ? -0.25f : 0.25f;
        }
        targetX = nextX;
        targetZ = nextZ;
    } else if (key == GLUT_KEY_DOWN) {
        float nextX = targetX - sinf(targetYaw) * 0.32f;
        float nextZ = targetZ - cosf(targetYaw) * 0.32f;
        nextX = fmaxf(-10.6f, fminf(10.6f, nextX));
        nextZ = fmaxf(-7.3f, fminf(7.3f, nextZ));
        if (((targetX < 0.0f && nextX >= 0.0f) || (targetX > 0.0f && nextX <= 0.0f)) &&
            fabsf(nextZ) > 1.25f) {
            nextX = targetX < 0.0f ? -0.25f : 0.25f;
        }
        targetX = nextX;
        targetZ = nextZ;
    }
}

void reshape(int width, int height) {
    windowWidth = (float)(width > 0 ? width : 1);
    windowHeight = (float)(height > 0 ? height : 1);
    glViewport(0, 0, width, height);
}

int main(int argc, char** argv) {
    glutInit(&argc, argv);
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGBA | GLUT_DEPTH);
    glutInitWindowSize(1000, 700);
    glutCreateWindow("MSM8960 AP - Dual Core");

    srand((unsigned int)time(NULL));
    ceilingBlue[0] = randomColor(0.005f, 0.025f, 0.025f, 0.09f, 0.20f, 0.42f);
    ceilingBlue[1] = randomColor(0.005f, 0.025f, 0.025f, 0.09f, 0.20f, 0.42f);
    ceilingGreen[0] = randomColor(0.005f, 0.025f, 0.12f, 0.30f, 0.08f, 0.20f);
    ceilingGreen[1] = randomColor(0.005f, 0.025f, 0.12f, 0.30f, 0.08f, 0.20f);
    initializeRegisters();
    initializeDoors();

    int now = glutGet(GLUT_ELAPSED_TIME);
    for (int i = 0; i < 3; ++i) {
        bolts[i].startMs = 0;
        bolts[i].endMs = 0;
        bolts[i].nextMs = now + 500 + rand() % 2500;
    }
    nextQuakeMs = now + 2200 + rand() % 4500;

    glClearColor(0.005f, 0.015f, 0.04f, 1.0f);
    glEnable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glutDisplayFunc(display);
    glutReshapeFunc(reshape);
    glutSpecialFunc(special);
    glutTimerFunc(16, update, 0);
    glutMainLoop();
    return 0;
}
