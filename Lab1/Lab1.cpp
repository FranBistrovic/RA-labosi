#include <iostream>
#include <fstream>
#include <vector>
#include <GL/glew.h>
#include <GL/freeglut.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <assimp/Importer.hpp>
#include <assimp/scene.h>
#include <assimp/postprocess.h>
#include <cmath>
#include "util.hpp"

using namespace std;

GLuint programID;
GLuint curveVAO;
GLuint tangentVAO;
GLuint currentTangentVAO;
GLuint currentTangentVBO;
GLuint MVPMatrixID;
GLuint meshVAO;

vector<glm::vec3> controlPoints;
vector<glm::vec3> curvePoints;
vector<glm::vec3> tangentPoints;
vector<glm::vec3> meshVertices;
vector<GLuint> meshIndices;

glm::mat4 normMatrix;
glm::mat4 lastDCM(1.0f);

int segment = 0;
int method = 0;
float currentT = 0.0f;

bool loadControlPoints(const char* path) {
    ifstream file(path);
    if (!file) {
        cout << "Unable to open " << path << endl;
        return false;
    }
    glm::vec3 p;
    while (file >> p.x >> p.y >> p.z)
        controlPoints.push_back(p);
    cout << "Points loaded: " << controlPoints.size() << endl;
    return controlPoints.size() >= 4;
}

glm::vec3 bsplinePoint(glm::vec3 r0, glm::vec3 r1, glm::vec3 r2, glm::vec3 r3, float t) {
    float b0 = (1 - t) * (1 - t) * (1 - t) / 6;
    float b1 = (3 * t * t * t - 6 * t * t + 4) / 6;
    float b2 = (-3 * t * t * t + 3 * t * t + 3 * t + 1) / 6;
    float b3 = t * t * t / 6;
    return b0 * r0 + b1 * r1 + b2 * r2 + b3 * r3;
}

glm::vec3 bsplineTangent(glm::vec3 r0, glm::vec3 r1, glm::vec3 r2, glm::vec3 r3, float t) {
    float d0 = (-t * t + 2 * t - 1) / 2;
    float d1 = (3 * t * t - 4 * t) / 2;
    float d2 = (-3 * t * t + 2 * t + 1) / 2;
    float d3 = t * t / 2;
    return d0 * r0 + d1 * r1 + d2 * r2 + d3 * r3;
}

glm::vec3 bsplineSecond(glm::vec3 r0, glm::vec3 r1, glm::vec3 r2, glm::vec3 r3, float t) {
    return (1 - t) * r0 + (3 * t - 2) * r1 + (1 - 3 * t) * r2 + t * r3;
}

glm::mat4 rotationAxisAngle(glm::vec3 s, glm::vec3 e) {
    glm::vec3 os = glm::cross(s, e);
    float cosPhi = glm::dot(s, e) / (glm::length(s) * glm::length(e));
    float phi = acos(glm::clamp(cosPhi, -1.0f, 1.0f));
    if (glm::length(os) < 1e-6f)
        return glm::mat4(1.0f);
    return glm::rotate(glm::mat4(1.0f), phi, glm::normalize(os));
}

bool rotationDCM(glm::vec3 d1, glm::vec3 d2, glm::mat4& R) {
    glm::vec3 n = glm::cross(d1, d2);
    if (glm::length(n) < 1e-6f)
        return false;
    glm::vec3 w = glm::normalize(d1);
    glm::vec3 u = glm::normalize(n);
    glm::vec3 v = glm::cross(w, u);
    R = glm::mat4(1.0f);
    R[0] = glm::vec4(u, 0.0f);
    R[1] = glm::vec4(v, 0.0f);
    R[2] = glm::vec4(w, 0.0f);
    return true;
}

void computeCurve() {
    int segments = (int)controlPoints.size() - 3;
    for (int i = 0; i < segments; ++i)
        for (int k = 0; k <= 20; ++k) {
            float t = k / 20.0f;
            curvePoints.push_back(bsplinePoint(controlPoints[i], controlPoints[i + 1], controlPoints[i + 2], controlPoints[i + 3], t));
        }
}

void computeTangents() {
    int segments = (int)controlPoints.size() - 3;
    for (int i = 0; i < segments; ++i)
        for (int k = 0; k < 4; ++k) {
            float t = k / 4.0f;
            glm::vec3 p = bsplinePoint(controlPoints[i], controlPoints[i + 1], controlPoints[i + 2], controlPoints[i + 3], t);
            glm::vec3 d = bsplineTangent(controlPoints[i], controlPoints[i + 1], controlPoints[i + 2], controlPoints[i + 3], t);
            tangentPoints.push_back(p);
            tangentPoints.push_back(p + 5.0f * glm::normalize(d));
        }
}

GLuint createVAO(const vector<glm::vec3>& points, glm::vec3 color) {
    GLuint vao;
    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);

    GLuint vertexbuffer;
    glGenBuffers(1, &vertexbuffer);
    glBindBuffer(GL_ARRAY_BUFFER, vertexbuffer);
    glBufferData(GL_ARRAY_BUFFER, points.size() * sizeof(glm::vec3), points.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, (void*)0);

    vector<glm::vec3> colors(points.size(), color);

    GLuint colorbuffer;
    glGenBuffers(1, &colorbuffer);
    glBindBuffer(GL_ARRAY_BUFFER, colorbuffer);
    glBufferData(GL_ARRAY_BUFFER, colors.size() * sizeof(glm::vec3), colors.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 0, (void*)0);

    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    return vao;
}

GLuint createMeshVAO() {
    GLuint vao = createVAO(meshVertices, glm::vec3(0.1f, 0.2f, 0.6f));

    GLuint indexbuffer;
    glGenBuffers(1, &indexbuffer);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, indexbuffer);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, meshIndices.size() * sizeof(GLuint), meshIndices.data(), GL_STATIC_DRAW);
    return vao;
}

GLuint createCurrentTangentVAO() {
    GLuint vao;
    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);

    glm::vec3 points[2] = { glm::vec3(0.0f), glm::vec3(0.0f) };
    glGenBuffers(1, &currentTangentVBO);
    glBindBuffer(GL_ARRAY_BUFFER, currentTangentVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(points), points, GL_DYNAMIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, (void*)0);

    glm::vec3 colors[2] = { glm::vec3(0.8f, 0.0f, 0.8f), glm::vec3(0.8f, 0.0f, 0.8f) };
    GLuint colorbuffer;
    glGenBuffers(1, &colorbuffer);
    glBindBuffer(GL_ARRAY_BUFFER, colorbuffer);
    glBufferData(GL_ARRAY_BUFFER, sizeof(colors), colors, GL_STATIC_DRAW);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 0, (void*)0);

    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    return vao;
}

void myDisplay() {
    glClearColor(1, 1, 1, 0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    glm::mat4 projection = glm::perspective(glm::radians(45.0f), 800.0f / 600.0f, 0.1f, 500.0f);
    glm::mat4 view = glm::lookAt(
        glm::vec3(45, -45, 45),
        glm::vec3(5, 5, 27.5f),
        glm::vec3(0, 0, 1)
    );
    glm::mat4 model = glm::mat4(1.0f);
    glm::mat4 mvp = projection * view * model;

    glm::vec3 r0 = controlPoints[segment];
    glm::vec3 r1 = controlPoints[segment + 1];
    glm::vec3 r2 = controlPoints[segment + 2];
    glm::vec3 r3 = controlPoints[segment + 3];
    glm::vec3 p = bsplinePoint(r0, r1, r2, r3, currentT);
    glm::vec3 e = bsplineTangent(r0, r1, r2, r3, currentT);

    glUseProgram(programID);
    glUniformMatrix4fv(MVPMatrixID, 1, GL_FALSE, &mvp[0][0]);

    glBindVertexArray(curveVAO);
    glDrawArrays(GL_LINE_STRIP, 0, (GLsizei)curvePoints.size());

    glBindVertexArray(tangentVAO);
    glDrawArrays(GL_LINES, 0, (GLsizei)tangentPoints.size());

    glm::vec3 tangentLine[2] = { p, p + 8.0f * glm::normalize(e) };
    glBindBuffer(GL_ARRAY_BUFFER, currentTangentVBO);
    glBufferSubData(GL_ARRAY_BUFFER, 0, sizeof(tangentLine), tangentLine);
    glBindVertexArray(currentTangentVAO);
    glDrawArrays(GL_LINES, 0, 2);

    glm::mat4 R;
    if (method == 0) {
        R = rotationAxisAngle(glm::vec3(0, 0, 1), e);
    }
    else {
        glm::vec3 e2 = bsplineSecond(r0, r1, r2, r3, currentT);
        rotationDCM(e, e2, lastDCM);
        R = lastDCM;
    }
    glm::mat4 meshModel = glm::translate(glm::mat4(1.0f), p) * R * normMatrix;
    glm::mat4 meshMVP = projection * view * meshModel;
    glUniformMatrix4fv(MVPMatrixID, 1, GL_FALSE, &meshMVP[0][0]);

    glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
    glBindVertexArray(meshVAO);
    glDrawElements(GL_TRIANGLES, (GLsizei)meshIndices.size(), GL_UNSIGNED_INT, (void*)0);
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);

    glutSwapBuffers();
}

bool loadModel(const char* path) {
    Assimp::Importer importer;
    const aiScene* scene = importer.ReadFile(path, aiProcess_Triangulate | aiProcess_JoinIdenticalVertices);
    if (!scene || scene->mNumMeshes == 0) {
        cout << "Unable to load " << path << ": " << importer.GetErrorString() << endl;
        return false;
    }
    for (unsigned m = 0; m < scene->mNumMeshes; ++m) {
        const aiMesh* mesh = scene->mMeshes[m];
        GLuint offset = (GLuint)meshVertices.size();
        for (unsigned v = 0; v < mesh->mNumVertices; ++v)
            meshVertices.push_back(glm::vec3(mesh->mVertices[v].x, mesh->mVertices[v].y, mesh->mVertices[v].z));
        for (unsigned f = 0; f < mesh->mNumFaces; ++f) {
            const aiFace& face = mesh->mFaces[f];
            if (face.mNumIndices != 3) continue;
            meshIndices.push_back(offset + face.mIndices[0]);
            meshIndices.push_back(offset + face.mIndices[1]);
            meshIndices.push_back(offset + face.mIndices[2]);
        }
    }
    glm::vec3 minV = meshVertices[0], maxV = meshVertices[0];
    for (const glm::vec3& v : meshVertices) {
        minV = glm::min(minV, v);
        maxV = glm::max(maxV, v);
    }
    glm::vec3 size = maxV - minV;
    glm::vec3 center = (minV + maxV) / 2.0f;
    float maxSize = glm::max(size.x, glm::max(size.y, size.z));
    normMatrix = glm::scale(glm::mat4(1.0f), glm::vec3(4.0f / maxSize));
    normMatrix = glm::translate(normMatrix, -center);

    cout << "Model: " << meshVertices.size() << " vertices, " << meshIndices.size() / 3 << " triangles" << endl;
    cout << "Size: x = " << size.x << ", y = " << size.y << ", z = " << size.z << endl;
    return true;
}

void timer(int) {
    currentT += 0.005f;
    if (currentT > 1.0f) {
        currentT -= 1.0f;
        segment = (segment + 1) % ((int)controlPoints.size() - 3);
    }
    glutPostRedisplay();
    glutTimerFunc(16, timer, 0);
}

void keyboard(unsigned char key, int, int) {
    if (key == 'm') {
        method = 1 - method;
        cout << "Method: " << (method == 0 ? "axis-angle" : "DCM") << endl;
    }
}

void init_data() {
    curveVAO = createVAO(curvePoints, glm::vec3(0.0f, 0.6f, 0.2f));
    tangentVAO = createVAO(tangentPoints, glm::vec3(0.9f, 0.5f, 0.0f));
    currentTangentVAO = createCurrentTangentVAO();
    meshVAO = createMeshVAO();

    programID = loadShaders("SimpleVertexShader.vertexshader", "SimpleFragmentShader.fragmentshader");
    MVPMatrixID = glGetUniformLocation(programID, "MVP");
}

int main(int argc, char** argv) {
    if (!loadControlPoints("spirala.txt")) return 1;
    computeCurve();
    computeTangents();
    if (!loadModel("modeli/aircraft747.obj")) return 1;

    glutInit(&argc, argv);
    glutInitContextVersion(3, 3);
    glutInitContextProfile(GLUT_CORE_PROFILE);

    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGBA | GLUT_DEPTH);
    glutInitWindowSize(800, 600);
    glutCreateWindow("RA Lab1");

    glewExperimental = GL_TRUE;
    glewInit();

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);

    init_data();

    glutDisplayFunc(myDisplay);
    glutKeyboardFunc(keyboard);
    glutTimerFunc(16, timer, 0);

    glutMainLoop();
    return 0;
}