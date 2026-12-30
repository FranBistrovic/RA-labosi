#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>
#include <iostream>
#include <vector>
#include <GL/glew.h>
#include <GL/freeglut.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include "util.hpp"
#include <cstdlib>
#include <ctime>
#include <cmath>
#include <random>

using namespace std;

GLuint programID;
GLuint MVPMatrixID;
GLuint particleProgramID;
GLuint particleMVPMatrixID;
GLuint particleTextureID;
GLuint sparkTexture;

struct Particle {
    glm::vec3 position;
    glm::vec3 velocity;
    float age;
    float lifetime;
    int type;
};

vector<Particle> particles;

const int MAX_PARTICLES = 2000;
GLuint particleVAO;
GLuint particlePositionVBO;
GLuint particleColorVBO;
GLuint particleUVVBO;

int lastTime = 0;

const float WALL_X = 10.0f;
const float WALL_BOTTOM = -10.0f;
const float WALL_TOP = 20.0f;
const float WALL_HALF_WIDTH = 10.0f;
GLuint wallVAO;

float cameraAngle = 0.0f;
float cameraDistance = 30.0f;
const glm::vec3 CAMERA_TARGET = glm::vec3(0.0f, 5.0f, 0.0f);

const glm::vec3 GRAVITY = glm::vec3(0.0f, -9.81f, 0.0f);

bool mouseHeld = false;
int mouseX = 0;
int mouseY = 0;
float fireTimer = 0.0f;
const float FIRE_INTERVAL = 0.1f;
default_random_engine generator((unsigned)time(NULL));
normal_distribution<float> sparkCountDistribution(30.0f, 8.0f);

float randomFloat(float minValue, float maxValue) {
    float r = rand() / (float)RAND_MAX;
    return minValue + r * (maxValue - minValue);
}

void spawnBullet(glm::vec3 start) {
    if ((int)particles.size() >= MAX_PARTICLES)
        return;

    Particle p;
    p.position = start;
    p.velocity.x = 120.0f;
    p.velocity.y = randomFloat(-5.0f, 5.0f);
    p.velocity.z = randomFloat(-8.0f, 8.0f);
    p.age = 0.0f;
    p.lifetime = 2.0f;
    p.type = 0;
    particles.push_back(p);
}

void spawnSparks(glm::vec3 point, int count) {
    for (int i = 0; i < count; i++) {
        if ((int)particles.size() >= MAX_PARTICLES)
            return;

        Particle s;
        s.position = point;
        s.velocity.x = randomFloat(-8.0f, -1.0f);
        s.velocity.y = randomFloat(-2.0f, 8.0f);
        s.velocity.z = randomFloat(-3.0f, 3.0f);
        s.age = 0.0f;
        s.lifetime = randomFloat(0.5f, 1.5f);
        s.type = 1;
        particles.push_back(s);
    }
}

void spawnFlash(glm::vec3 point) {
    if ((int)particles.size() >= MAX_PARTICLES)
        return;

    Particle f;
    f.position = point;
    f.velocity = glm::vec3(0.0f, 0.0f, 0.0f);
    f.age = 0.0f;
    f.lifetime = 0.08f;
    f.type = 2;
    particles.push_back(f);
}

void spawnGlow(glm::vec3 point) {
    if ((int)particles.size() >= MAX_PARTICLES)
        return;

    Particle g;
    g.position = point;
    g.position.x = WALL_X - 0.05f;
    g.velocity = glm::vec3(0.0f, 0.0f, 0.0f);
    g.age = 0.0f;
    g.lifetime = 2.5f;
    g.type = 3;
    particles.push_back(g);
}

GLuint createWallVAO() {
    glm::vec3 points[6] = {
        glm::vec3(WALL_X, WALL_BOTTOM, -WALL_HALF_WIDTH),
        glm::vec3(WALL_X, WALL_BOTTOM, WALL_HALF_WIDTH),
        glm::vec3(WALL_X, WALL_TOP, WALL_HALF_WIDTH),
        glm::vec3(WALL_X, WALL_BOTTOM, -WALL_HALF_WIDTH),
        glm::vec3(WALL_X, WALL_TOP, WALL_HALF_WIDTH),
        glm::vec3(WALL_X, WALL_TOP, -WALL_HALF_WIDTH)
    };

    glm::vec3 dark = glm::vec3(0.25f, 0.25f, 0.3f);
    glm::vec3 light = glm::vec3(0.45f, 0.45f, 0.5f);
    glm::vec3 colors[6] = { dark, light, light, dark, light, dark };

    GLuint vao;
    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);

    GLuint vertexbuffer;
    glGenBuffers(1, &vertexbuffer);
    glBindBuffer(GL_ARRAY_BUFFER, vertexbuffer);
    glBufferData(GL_ARRAY_BUFFER, sizeof(points), points, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, (void*)0);

    GLuint colorbuffer;
    glGenBuffers(1, &colorbuffer);
    glBindBuffer(GL_ARRAY_BUFFER, colorbuffer);
    glBufferData(GL_ARRAY_BUFFER, sizeof(colors), colors, GL_STATIC_DRAW);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 0, (void*)0);

    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    return vao;
}

glm::mat4 rotationAxisAngle(glm::vec3 s, glm::vec3 e) {
    glm::vec3 os = glm::cross(s, e);
    float cosPhi = glm::dot(s, e) / (glm::length(s) * glm::length(e));
    float phi = acos(glm::clamp(cosPhi, -1.0f, 1.0f));
    if (glm::length(os) < 1e-6f)
        return glm::mat4(1.0f);
    return glm::rotate(glm::mat4(1.0f), phi, glm::normalize(os));
}

glm::vec3 getCameraPosition() {
    float angle = glm::radians(cameraAngle);
    glm::vec3 position;
    position.x = CAMERA_TARGET.x + cameraDistance * sin(angle);
    position.y = CAMERA_TARGET.y;
    position.z = CAMERA_TARGET.z + cameraDistance * cos(angle);
    return position;
}

GLuint loadTexture(const char* path) {
    int width, height, channels;
    stbi_set_flip_vertically_on_load(1);
    unsigned char* data = stbi_load(path, &width, &height, &channels, 4);
    if (data == NULL) {
        cout << "Unable to load " << path << endl;
        return 0;
    }

    GLuint texture;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    stbi_image_free(data);
    cout << "Texture " << path << ": " << width << "x" << height << ", channels: " << channels << endl;
    return texture;
}

GLuint createParticleVAO() {
    GLuint vao;
    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);

    glGenBuffers(1, &particlePositionVBO);
    glBindBuffer(GL_ARRAY_BUFFER, particlePositionVBO);
    glBufferData(GL_ARRAY_BUFFER, MAX_PARTICLES * 6 * sizeof(glm::vec3), NULL, GL_DYNAMIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, (void*)0);

    glGenBuffers(1, &particleColorVBO);
    glBindBuffer(GL_ARRAY_BUFFER, particleColorVBO);
    glBufferData(GL_ARRAY_BUFFER, MAX_PARTICLES * 6 * sizeof(glm::vec3), NULL, GL_DYNAMIC_DRAW);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 0, (void*)0);

    glGenBuffers(1, &particleUVVBO);
    glBindBuffer(GL_ARRAY_BUFFER, particleUVVBO);
    glBufferData(GL_ARRAY_BUFFER, MAX_PARTICLES * 6 * sizeof(glm::vec2), NULL, GL_DYNAMIC_DRAW);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 0, (void*)0);

    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    glEnableVertexAttribArray(2);
    return vao;
}

void drawParticles(glm::mat4 mvp) {
    vector<glm::vec3> positions;
    vector<glm::vec3> colors;
    vector<glm::vec2> uvs;

    glm::vec3 cameraPosition = getCameraPosition();

    for (int i = 0; i < (int)particles.size() && i < MAX_PARTICLES; i++) {
        glm::vec3 center = particles[i].position;
        glm::vec3 color;
        float halfWidth;
        float halfHeight;

        float t = particles[i].age / particles[i].lifetime;
        if (t > 1.0f)
            t = 1.0f;

        if (particles[i].type == 0) {
            color = glm::vec3(1.0f, 1.0f, 0.7f);
            halfWidth = 1.5f;
            halfHeight = 0.2f;
        }
        else if (particles[i].type == 1) {
            glm::vec3 young = glm::vec3(1.0f, 0.8f, 0.3f);
            glm::vec3 old = glm::vec3(1.0f, 0.15f, 0.0f);
            color = (young * (1.0f - t) + old * t) * (1.0f - t * t);
            halfWidth = 0.5f * (1.0f - 0.5f * t);
            halfHeight = halfWidth;
        }
        else if (particles[i].type == 2) {
            color = glm::vec3(1.0f, 0.9f, 0.6f) * (1.0f - t);
            halfWidth = 1.2f;
            halfHeight = 1.2f;
        }
        else {
            color = glm::vec3(1.0f, 0.35f, 0.05f) * (1.0f - t);
            halfWidth = 0.6f;
            halfHeight = 0.6f;
        }

        glm::vec3 toCamera = cameraPosition - center;
        glm::vec3 right;
        glm::vec3 up;

        if (particles[i].type == 0) {
            glm::vec3 flight = glm::normalize(particles[i].velocity);
            glm::vec3 side = glm::normalize(glm::cross(toCamera, flight));
            right = flight * halfWidth;
            up = side * halfHeight;
        }
        else if (particles[i].type == 3) {
            right = glm::vec3(0.0f, 0.0f, halfWidth);
            up = glm::vec3(0.0f, halfHeight, 0.0f);
        }
        else {
            glm::mat4 R = rotationAxisAngle(glm::vec3(0.0f, 0.0f, 1.0f), toCamera);
            right = glm::vec3(R * glm::vec4(halfWidth, 0.0f, 0.0f, 0.0f));
            up = glm::vec3(R * glm::vec4(0.0f, halfHeight, 0.0f, 0.0f));
        }

        glm::vec3 bottomLeft = center - right - up;
        glm::vec3 bottomRight = center + right - up;
        glm::vec3 topRight = center + right + up;
        glm::vec3 topLeft = center - right + up;

        positions.push_back(bottomLeft);
        positions.push_back(bottomRight);
        positions.push_back(topRight);
        positions.push_back(bottomLeft);
        positions.push_back(topRight);
        positions.push_back(topLeft);

        uvs.push_back(glm::vec2(0.0f, 0.0f));
        uvs.push_back(glm::vec2(1.0f, 0.0f));
        uvs.push_back(glm::vec2(1.0f, 1.0f));
        uvs.push_back(glm::vec2(0.0f, 0.0f));
        uvs.push_back(glm::vec2(1.0f, 1.0f));
        uvs.push_back(glm::vec2(0.0f, 1.0f));

        for (int k = 0; k < 6; k++)
            colors.push_back(color);
    }

    if (positions.size() == 0)
        return;

    glBindBuffer(GL_ARRAY_BUFFER, particlePositionVBO);
    glBufferSubData(GL_ARRAY_BUFFER, 0, positions.size() * sizeof(glm::vec3), positions.data());

    glBindBuffer(GL_ARRAY_BUFFER, particleColorVBO);
    glBufferSubData(GL_ARRAY_BUFFER, 0, colors.size() * sizeof(glm::vec3), colors.data());

    glBindBuffer(GL_ARRAY_BUFFER, particleUVVBO);
    glBufferSubData(GL_ARRAY_BUFFER, 0, uvs.size() * sizeof(glm::vec2), uvs.data());

    glUseProgram(particleProgramID);
    glUniformMatrix4fv(particleMVPMatrixID, 1, GL_FALSE, &mvp[0][0]);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, sparkTexture);
    glUniform1i(particleTextureID, 0);

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    glDepthMask(GL_FALSE);

    glBindVertexArray(particleVAO);
    glDrawArrays(GL_TRIANGLES, 0, (GLsizei)positions.size());

    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

glm::mat4 getProjection() {
    float width = (float)glutGet(GLUT_WINDOW_WIDTH);
    float height = (float)glutGet(GLUT_WINDOW_HEIGHT);
    return glm::perspective(glm::radians(45.0f), width / height, 0.1f, 500.0f);
}

glm::mat4 getView() {
    return glm::lookAt(getCameraPosition(), CAMERA_TARGET, glm::vec3(0, 1, 0));
}

void myDisplay() {
    glClearColor(0.1f, 0.1f, 0.15f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    glm::mat4 projection = getProjection();
    glm::mat4 view = getView();
    glm::mat4 model = glm::mat4(1.0f);
    glm::mat4 mvp = projection * view * model;

    glUseProgram(programID);
    glUniformMatrix4fv(MVPMatrixID, 1, GL_FALSE, &mvp[0][0]);

    glBindVertexArray(wallVAO);
    glDrawArrays(GL_TRIANGLES, 0, 6);

    drawParticles(mvp);

    glutSwapBuffers();
}

void ageParticles(float dt) {
    for (int i = 0; i < (int)particles.size(); i++) {
        particles[i].age += dt;
    }
}

void removeDeadParticles() {
    for (int i = (int)particles.size() - 1; i >= 0; i--) {
        if (particles[i].age > particles[i].lifetime) {
            particles[i] = particles[particles.size() - 1];
            particles.pop_back();
        }
    }
}

void moveParticles(float dt) {
    for (int i = 0; i < (int)particles.size(); i++) {
        if (particles[i].type == 0 || particles[i].type == 1)
            particles[i].velocity += GRAVITY * dt;
        particles[i].position += particles[i].velocity * dt;
    }
}

void checkWallHits(float dt) {
    int count = (int)particles.size();
    for (int i = 0; i < count; i++) {
        bool insideWall = particles[i].position.y >= WALL_BOTTOM && particles[i].position.y <= WALL_TOP
            && particles[i].position.z >= -WALL_HALF_WIDTH && particles[i].position.z <= WALL_HALF_WIDTH;

        float previousX = particles[i].position.x - particles[i].velocity.x * dt;
        bool crossedWall = previousX < WALL_X && particles[i].position.x >= WALL_X;

        if (particles[i].type == 0 && crossedWall && insideWall) {

            glm::vec3 hitPoint = particles[i].position;
            hitPoint.x = WALL_X;

            particles[i].position = hitPoint;
            particles[i].age = particles[i].lifetime + 1.0f;

            int sparkCount = (int)round(sparkCountDistribution(generator));
            if (sparkCount < 5)
                sparkCount = 5;

            spawnSparks(hitPoint, sparkCount);
            spawnGlow(hitPoint);
        }
    }
}

glm::vec3 screenToWorld(int x, int y) {
    float width = (float)glutGet(GLUT_WINDOW_WIDTH);
    float height = (float)glutGet(GLUT_WINDOW_HEIGHT);
    glm::vec4 viewport = glm::vec4(0.0f, 0.0f, width, height);

    float winX = (float)x;
    float winY = height - (float)y;

    glm::vec3 nearPoint = glm::unProject(glm::vec3(winX, winY, 0.0f), getView(), getProjection(), viewport);
    glm::vec3 farPoint = glm::unProject(glm::vec3(winX, winY, 1.0f), getView(), getProjection(), viewport);

    glm::vec3 direction = farPoint - nearPoint;
    float t = -nearPoint.z / direction.z;
    return nearPoint + t * direction;
}

void shoot(int x, int y) {
    glm::vec3 point = screenToWorld(x, y);
    if (point.x >= WALL_X)
        return;
    spawnBullet(point);
    spawnFlash(point);
}

void timer(int) {
    int currentTime = glutGet(GLUT_ELAPSED_TIME);
    float dt = (currentTime - lastTime) / 1000.0f;
    lastTime = currentTime;
    if (dt > 0.05f)
        dt = 0.05f;

    ageParticles(dt);
    removeDeadParticles();

    if (mouseHeld) {
        fireTimer += dt;
        if (fireTimer >= FIRE_INTERVAL) {
            fireTimer -= FIRE_INTERVAL;
            shoot(mouseX, mouseY);
        }
    }

    moveParticles(dt);
    checkWallHits(dt);

    glutPostRedisplay();
    glutTimerFunc(16, timer, 0);
}

void specialKeys(int key, int, int) {
    if (key == GLUT_KEY_LEFT)
        cameraAngle -= 5.0f;
    if (key == GLUT_KEY_RIGHT)
        cameraAngle += 5.0f;
    if (key == GLUT_KEY_UP)
        cameraDistance -= 2.0f;
    if (key == GLUT_KEY_DOWN)
        cameraDistance += 2.0f;

    if (cameraAngle < -70.0f)
        cameraAngle = -70.0f;
    if (cameraAngle > 30.0f)
        cameraAngle = 30.0f;
    if (cameraDistance < 10.0f)
        cameraDistance = 10.0f;
    if (cameraDistance > 60.0f)
        cameraDistance = 60.0f;
}

void mouse(int button, int state, int x, int y) {
    if (button == GLUT_LEFT_BUTTON && state == GLUT_DOWN) {
        mouseHeld = true;
        mouseX = x;
        mouseY = y;
        fireTimer = 0.0f;
        shoot(x, y);
    }
    if (button == GLUT_LEFT_BUTTON && state == GLUT_UP) {
        mouseHeld = false;
    }
}

void mouseMotion(int x, int y) {
    mouseX = x;
    mouseY = y;
}

void keyboard(unsigned char key, int, int) {
    if (key == ' ')
        shoot(mouseX, mouseY);
}

void init_data() {
    programID = loadShaders("SimpleVertexShader.vertexshader", "SimpleFragmentShader.fragmentshader");
    MVPMatrixID = glGetUniformLocation(programID, "MVP");

    particleProgramID = loadShaders("ParticleVertexShader.vertexshader", "ParticleFragmentShader.fragmentshader");
    particleMVPMatrixID = glGetUniformLocation(particleProgramID, "MVP");
    particleTextureID = glGetUniformLocation(particleProgramID, "particleTexture");

    sparkTexture = loadTexture("iskrica.tga");

    wallVAO = createWallVAO();
    particleVAO = createParticleVAO();
}

int main(int argc, char** argv) {
    srand((unsigned)time(NULL));

    glutInit(&argc, argv);
    glutInitContextVersion(3, 3);
    glutInitContextProfile(GLUT_CORE_PROFILE);

    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGBA | GLUT_DEPTH);
    glutInitWindowSize(800, 600);
    glutCreateWindow("RA Lab2 - Sustav cestica");

    glewExperimental = GL_TRUE;
    glewInit();

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);

    init_data();

    glutDisplayFunc(myDisplay);

    glutMouseFunc(mouse);
    glutSpecialFunc(specialKeys);
    glutMotionFunc(mouseMotion);
    glutPassiveMotionFunc(mouseMotion);
    glutKeyboardFunc(keyboard);
    glutIgnoreKeyRepeat(1);

    lastTime = glutGet(GLUT_ELAPSED_TIME);
    glutTimerFunc(16, timer, 0);

    glutMainLoop();
    return 0;
}