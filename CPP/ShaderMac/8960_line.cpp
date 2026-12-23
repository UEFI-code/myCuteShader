#include <GLUT/glut.h>
#include <OpenGL/gl.h>
#include <OpenGL/glu.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static GLuint shaderProgram;
static GLint timeLocation;
static GLint realTimeLocation;
static GLint resolutionLocation;
static GLint cameraZLocation;
static GLint quakeLocation;
static GLint impactLocation;
static GLfloat animationTime = 0.0f;
static GLfloat cameraZ = 0.0f;
static GLfloat targetCameraZ = 0.0f;
static GLfloat windowWidth = 800.0f;
static GLfloat windowHeight = 600.0f;
static int lastMovementUpdateMs = 0;
static int quakeStartTimeMs = 0;
static int quakeEndTimeMs = 0;
static int nextQuakeTimeMs = 0;
static int impactStartTimeMs = 0;
static int impactEndTimeMs = 0;
static int nextImpactTimeMs = 0;

void display() {
    int now = glutGet(GLUT_ELAPSED_TIME);
    GLfloat quake = 0.0f;
    if (now < quakeEndTimeMs && quakeEndTimeMs > quakeStartTimeMs) {
        GLfloat progress = (GLfloat)(now - quakeStartTimeMs) /
            (GLfloat)(quakeEndTimeMs - quakeStartTimeMs);
        quake = sinf(progress * 3.14159f);
    }
    GLfloat impact = 0.0f;
    if (now < impactEndTimeMs && impactEndTimeMs > impactStartTimeMs) {
        GLfloat progress = (GLfloat)(now - impactStartTimeMs) /
            (GLfloat)(impactEndTimeMs - impactStartTimeMs);
        impact = expf(-progress * 3.2f);
    }

    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glUniform1f(timeLocation, animationTime);
    glUniform1f(realTimeLocation, (GLfloat)now * 0.001f);
    glUniform2f(resolutionLocation, windowWidth, windowHeight);
    glUniform1f(cameraZLocation, cameraZ);
    glUniform1f(quakeLocation, quake);
    glUniform1f(impactLocation, impact);

    glBegin(GL_QUADS);
        glVertex2f(-1.0f, -1.0f);
        glVertex2f(1.0f, -1.0f);
        glVertex2f(1.0f, 1.0f);
        glVertex2f(-1.0f, 1.0f);
    glEnd();

    glutSwapBuffers();
}

void idle() {
    animationTime += 0.01f;
    int now = glutGet(GLUT_ELAPSED_TIME);
    if (lastMovementUpdateMs == 0) {
        lastMovementUpdateMs = now;
    }
    GLfloat deltaTime = (GLfloat)(now - lastMovementUpdateMs) * 0.001f;
    lastMovementUpdateMs = now;
    GLfloat movementBlend = 1.0f - expf(-deltaTime * 18.0f);
    cameraZ += (targetCameraZ - cameraZ) * movementBlend;
    glutPostRedisplay();
}

void updateEvents(int) {
    int now = glutGet(GLUT_ELAPSED_TIME);
    if (now >= nextQuakeTimeMs) {
        quakeStartTimeMs = now;
        quakeEndTimeMs = now + 450 + rand() % 800;
        nextQuakeTimeMs = quakeEndTimeMs + 3000 + rand() % 7000;
    }
    if (now >= nextImpactTimeMs) {
        impactStartTimeMs = now;
        impactEndTimeMs = now + 250;
        nextImpactTimeMs = impactEndTimeMs + 1000 + rand() % 9000;
    }

    glutPostRedisplay();
    glutTimerFunc(16, updateEvents, 0);
}

void reshape(int width, int height) {
    windowWidth = (GLfloat)width;
    windowHeight = (GLfloat)height;
    glViewport(0, 0, width, height);
}

void special(int key, int, int) {
    if (key == GLUT_KEY_UP) {
        targetCameraZ += 0.12f;
    }
}

GLuint compileShader(GLenum type, const char* source) {
    GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, NULL);
    glCompileShader(shader);

    GLint compiled = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
    if (!compiled) {
        char log[2048];
        GLsizei length = 0;
        glGetShaderInfoLog(shader, sizeof(log), &length, log);
        fprintf(stderr, "Shader compilation failed: %.*s\n", (int)length, log);
    }
    return shader;
}

void init() {
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);

    const char* vertexShaderSource =
        "#version 120\n"
        "void main() {\n"
        "    gl_Position = gl_Vertex;\n"
        "}\n";

    const char* fragmentShaderSource =
        "#version 120\n"
        "uniform float time;\n"
        "uniform float realTime;\n"
        "uniform vec2 resolution;\n"
        "uniform float cameraZ;\n"
        "uniform float quake;\n"
        "uniform float impact;\n"
        "float hash(float n) {\n"
        "    return fract(sin(n) * 43758.5453);\n"
        "}\n"
        "vec2 warpCorridor(vec3 p) {\n"
        "    float swayX = 0.22 * sin(p.z * 0.30 - time * 0.70) + 0.09 * sin(p.z * 0.73 + time * 0.40);\n"
        "    float swayY = 0.12 * sin(p.z * 0.25 + time * 0.52) + 0.05 * sin(p.z * 0.61 - time * 0.50);\n"
        "    float rippleX = 1.0 + 0.10 * sin(p.z * 0.54 - time * 0.90);\n"
        "    float rippleY = 1.0 + 0.06 * sin(p.z * 0.47 + time * 0.80);\n"
        "    return vec2((p.x - swayX) * rippleX, (p.y - swayY) * rippleY);\n"
        "}\n"
        "float gridLine(float x, float scale, float width) {\n"
        "    float d = abs(fract(x * scale + 0.5) - 0.5);\n"
        "    return 1.0 - smoothstep(width, width + 0.018, d);\n"
        "}\n"
        "void main() {\n"
        "    vec2 uv = (gl_FragCoord.xy / resolution) * 2.0 - 1.0;\n"
        "    uv.x *= resolution.x / resolution.y;\n"
        "    uv += quake * 0.032 * vec2(sin(time * 63.0) + 0.35 * sin(time * 119.0), cos(time * 57.0) + 0.4 * cos(time * 103.0));\n"
        "    vec3 ray = normalize(vec3(uv.x * 0.82, uv.y * 0.72, 1.0));\n"
        "    vec3 origin = vec3(0.0, 0.0, cameraZ);\n"
        "    float event = floor(time / 2.5);\n"
        "    float phase = mod(time, 2.5);\n"
        "    float flash = (1.0 - smoothstep(0.10, 0.31, phase)) * smoothstep(0.0, 0.025, phase);\n"
        "    float spread = smoothstep(0.0, 0.21, phase);\n"
        "    float travel = 0.0;\n"
        "    vec3 p = origin;\n"
        "    vec2 q = vec2(0.0);\n"
        "    bool hit = false;\n"
        "    bool endWall = false;\n"
        "    for (int i = 0; i < 140; ++i) {\n"
        "        p = origin + ray * travel;\n"
        "        if (p.z > cameraZ + 42.0) { endWall = true; break; }\n"
        "        q = warpCorridor(p);\n"
        "        float side = abs(1.18 - abs(q.x));\n"
        "        float floorCeiling = abs(0.96 - abs(q.y));\n"
        "        float d = min(side, floorCeiling);\n"
        "        if (d < 0.003) { hit = true; break; }\n"
        "        travel += max(d * 0.58, 0.008);\n"
        "    }\n"
        "    vec3 color = vec3(0.0);\n"
        "    if (hit) {\n"
        "        float sideDist = abs(1.18 - abs(q.x));\n"
        "        bool sideWall = sideDist < abs(0.96 - abs(q.y));\n"
        "        bool ceiling = q.y > 0.0;\n"
        "        float seam = max(gridLine(p.z, 0.48, 0.012), gridLine(sideWall ? q.y : q.x, 3.2, 0.018));\n"
        "        float rail = 1.0 - smoothstep(0.015, 0.045, abs(abs(q.x) - 0.78));\n"
        "        if (sideWall) {\n"
        "            color = vec3(0.008, 0.018, 0.026) + vec3(0.0, 0.11, 0.16) * seam * 0.45;\n"
        "        } else if (ceiling) {\n"
        "            float panelGlow = 0.5 + 0.5 * sin(p.z * 1.3 + time * 0.8);\n"
        "            color = vec3(0.018, 0.25, 0.32) + vec3(0.035, 0.24, 0.27) * panelGlow;\n"
        "            color += vec3(0.015, 0.19, 0.22) * seam;\n"
        "        } else {\n"
        "            color = vec3(0.045, 0.022, 0.012) + vec3(0.16, 0.075, 0.028) * seam * 0.42;\n"
        "            color += vec3(0.20, 0.09, 0.035) * rail * 0.35;\n"
        "        }\n"
        "        float flow = hash(event + 8.3) < 0.5 ? 1.0 : -1.0;\n"
        "        float depth = clamp((p.z - cameraZ) / 40.0, 0.0, 1.0);\n"
        "        float progress = flow > 0.0 ? depth : 1.0 - depth;\n"
        "        float edgeX = hash(event + 13.7) < 0.5 ? -1.08 : 1.08;\n"
        "        float centerX = (hash(event + 41.3) - 0.5) * 0.76;\n"
        "        float jag = (0.055 * sin(p.z * 5.3 + event * 3.1) + 0.025 * sin(p.z * 14.1 + event)) * sin(progress * 3.14159);\n"
        "        float mainPathX = mix(edgeX, centerX, progress) + jag;\n"
        "        float leftAge = clamp((progress - 0.18) * 1.5, 0.0, 1.0);\n"
        "        float rightAge = clamp((progress - 0.38) * 1.6, 0.0, 1.0);\n"
        "        float leftForkX = mainPathX - 1.05 * leftAge + 0.035 * sin(p.z * 8.7 + event * 2.0) * leftAge;\n"
        "        float rightForkX = mainPathX + 1.05 * rightAge + 0.035 * sin(p.z * 9.3 + event * 2.7) * rightAge;\n"
        "        float boltDist = abs(q.x - mainPathX);\n"
        "        boltDist = min(boltDist, mix(10.0, abs(q.x - leftForkX), step(0.18, progress)));\n"
        "        boltDist = min(boltDist, mix(10.0, abs(q.x - rightForkX), step(0.38, progress)));\n"
        "        float inBolt = (sideWall ? 0.0 : 1.0) * (1.0 - smoothstep(spread, spread + 0.045, progress));\n"
        "        float lightning = exp(-boltDist * 75.0) * inBolt * flash;\n"
        "        float glow = exp(-boltDist * 5.5) * inBolt * flash;\n"
        "        color += vec3(1.0, 0.018, 0.035) * lightning * 3.2;\n"
        "        color += vec3(0.8, 0.008, 0.025) * glow * 0.8;\n"
        "        float fog = exp(-travel * 0.025);\n"
        "        color = mix(vec3(0.002, 0.009, 0.014), color, fog);\n"
        "    } else if (endWall) {\n"
        "        color = vec3(0.006, 0.025, 0.034);\n"
        "    }\n"
        "    float verticalEvent = floor(realTime * 2.0);\n"
        "    float verticalPhase = mod(realTime, 0.5);\n"
        "    float verticalStrength = 0.82 + 0.38 * hash(verticalEvent + 91.7);\n"
        "    float verticalFlash = (1.0 - smoothstep(0.08, 0.30, verticalPhase)) * smoothstep(0.0, 0.025, verticalPhase) * verticalStrength;\n"
        "    float verticalSpread = smoothstep(0.0, 0.21, verticalPhase);\n"
        "    float boltZ = cameraZ + 2.8 + hash(verticalEvent + 103.7) * 15.0;\n"
        "    float boltTravel = (boltZ - origin.z) / ray.z;\n"
        "    vec3 boltPoint = origin + ray * boltTravel;\n"
        "    vec2 boltQ = warpCorridor(boltPoint);\n"
        "    bool fromCeiling = hash(verticalEvent + 117.2) < 0.5;\n"
        "    float verticalProgress = fromCeiling ? (0.96 - boltQ.y) / 1.92 : (boltQ.y + 0.96) / 1.92;\n"
        "    float boltCenterX = (hash(verticalEvent + 131.9) - 0.5) * 0.62;\n"
        "    float boltJag = 0.075 * sin(boltQ.y * 16.0 + verticalEvent * 3.7) + 0.04 * sin(boltQ.y * 37.0 + verticalEvent * 1.9);\n"
        "    float boltPathX = boltCenterX + boltJag;\n"
        "    float forkDirection = hash(verticalEvent + 149.3) < 0.5 ? -1.0 : 1.0;\n"
        "    float forkAgeA = clamp((verticalProgress - 0.26) * 1.8, 0.0, 1.0);\n"
        "    float forkAgeB = clamp((verticalProgress - 0.48) * 1.9, 0.0, 1.0);\n"
        "    float forkAgeC = clamp((verticalProgress - 0.66) * 2.8, 0.0, 1.0);\n"
        "    float forkPathA = boltPathX + forkDirection * 0.34 * forkAgeA;\n"
        "    float forkPathB = boltPathX - forkDirection * 0.27 * forkAgeB;\n"
        "    float forkPathC = boltPathX + forkDirection * 0.42 * forkAgeC + 0.04 * sin(boltQ.y * 29.0 + verticalEvent) * forkAgeC;\n"
        "    float verticalDistance = abs(boltQ.x - boltPathX);\n"
        "    verticalDistance = min(verticalDistance, mix(10.0, abs(boltQ.x - forkPathA), step(0.26, verticalProgress)));\n"
        "    verticalDistance = min(verticalDistance, mix(10.0, abs(boltQ.x - forkPathB), step(0.48, verticalProgress)));\n"
        "    verticalDistance = min(verticalDistance, mix(10.0, abs(boltQ.x - forkPathC), step(0.66, verticalProgress)));\n"
        "    float verticalFront = 1.0 - smoothstep(verticalSpread, verticalSpread + 0.04, verticalProgress);\n"
        "    float insideCorridor = (1.0 - smoothstep(1.14, 1.22, abs(boltQ.x))) * step(-0.96, boltQ.y) * step(boltQ.y, 0.96);\n"
        "    float inView = step(boltTravel, travel + 0.025) * insideCorridor * verticalFront * verticalFlash;\n"
        "    float verticalCore = exp(-verticalDistance * 72.0) * inView;\n"
        "    float verticalGlow = exp(-verticalDistance * 5.0) * inView;\n"
        "    color += vec3(1.0, 0.025, 0.04) * verticalCore * 5.2;\n"
        "    color += vec3(0.9, 0.012, 0.025) * verticalGlow * 1.5;\n"
        "    float vignette = 1.0 - 0.22 * dot(uv, uv);\n"
        "    color *= max(vignette, 0.0);\n"
        "    color += vec3(3.6, 3.8, 4.0) * impact;\n"
        "    color = vec3(1.0) - exp(-max(color, vec3(0.0)) * (1.0 + impact * 6.0));\n"
        "    gl_FragColor = vec4(color, 1.0);\n"
        "}\n";

    GLuint vertexShader = compileShader(GL_VERTEX_SHADER, vertexShaderSource);
    GLuint fragmentShader = compileShader(GL_FRAGMENT_SHADER, fragmentShaderSource);
    shaderProgram = glCreateProgram();
    glAttachShader(shaderProgram, vertexShader);
    glAttachShader(shaderProgram, fragmentShader);
    glLinkProgram(shaderProgram);

    GLint linked = GL_FALSE;
    glGetProgramiv(shaderProgram, GL_LINK_STATUS, &linked);
    if (!linked) {
        char log[2048];
        GLsizei length = 0;
        glGetProgramInfoLog(shaderProgram, sizeof(log), &length, log);
        fprintf(stderr, "Shader program link failed: %.*s\n", (int)length, log);
    }

    glUseProgram(shaderProgram);
    timeLocation = glGetUniformLocation(shaderProgram, "time");
    realTimeLocation = glGetUniformLocation(shaderProgram, "realTime");
    resolutionLocation = glGetUniformLocation(shaderProgram, "resolution");
    cameraZLocation = glGetUniformLocation(shaderProgram, "cameraZ");
    quakeLocation = glGetUniformLocation(shaderProgram, "quake");
    impactLocation = glGetUniformLocation(shaderProgram, "impact");
}

int main(int argc, char** argv) {
    glutInit(&argc, argv);
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGBA | GLUT_DEPTH);
    glutInitWindowSize(800, 600);
    glutCreateWindow("MSM8960 - Interconnect Hell - Signal Lines");
    srand((unsigned int)time(NULL));
    init();
    int now = glutGet(GLUT_ELAPSED_TIME);
    nextQuakeTimeMs = now + 2500 + rand() % 6000;
    nextImpactTimeMs = now + 2500 + rand() % 10000;
    glutDisplayFunc(display);
    glutReshapeFunc(reshape);
    glutIdleFunc(idle);
    glutSpecialFunc(special);
    glutTimerFunc(16, updateEvents, 0);
    glutMainLoop();
    return 0;
}
