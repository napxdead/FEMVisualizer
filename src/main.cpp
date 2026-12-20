#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

#include <iostream>
#include <algorithm>
#include <fstream>
#include "FEMData.hpp"
#include "QuadMeshGL.hpp"
#include "Shader.hpp"
#include "AxesBoxGL.hpp"

const char *VERT_SRC = R"(
#version 330 core
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec3 aNormal;
layout (location = 2) in float aValue;

uniform mat4 uMVP;

out vec3 vNormal;
out float vValue;

void main() {
    gl_Position = uMVP * vec4(aPos, 1.0);
    vNormal = aNormal;
    vValue = aValue;
}
)";

const char *FRAG_SRC = R"(
#version 330 core
in vec3 vNormal;
in float vValue;

uniform float uMin;
uniform float uMax;
uniform int uMode; // 0 = тепловая карта, 1 = одноцветная сетка/линии, 2 = серая (глубина)
uniform bool uUseLighting;

out vec4 FragColor;

vec3 jetColor(float t) {
    t = clamp(t, 0.0, 1.0);
    float r = clamp(1.5 - abs(4.0 * t - 3.0), 0.0, 1.0);
    float g = clamp(1.5 - abs(4.0 * t - 2.0), 0.0, 1.0);
    float b = clamp(1.5 - abs(4.0 * t - 1.0), 0.0, 1.0);
    return vec3(r, g, b);
}

void main() {
    if (uMode == 1) {
        FragColor = vec4(0.1, 0.1, 0.12, 1.0);
        return;
    }

    float t = (vValue - uMin) / max(uMax - uMin, 1e-6);
    vec3 baseColor = (uMode == 2) ? vec3(t) : jetColor(t);

    if (uUseLighting) {
        vec3 lightDir = normalize(vec3(0.5, 0.4, 0.8));
        float diff = abs(dot(normalize(vNormal), lightDir));
        float shade = 0.45 + 0.55 * diff;
        baseColor *= shade;
    }

    FragColor = vec4(baseColor, 1.0);
}
)";

// Состояние орбитальной камеры
struct CameraState
{
   float yaw = -0.8f;
   float pitch = 0.6f;
   float dist = 2.4f;
   bool topDown = false;
   bool dragging = false;
   double lastX = 0.0, lastY = 0.0;
} cam;

int main()
{
   if (!glfwInit()) return -1;
   glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
   glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
   glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

   GLFWwindow *window = glfwCreateWindow(1280, 800, "UMF Quad Visualizer (GLFW + OpenGL + ImGui)", nullptr, nullptr);
   if (!window) { glfwTerminate(); return -1; }
   glfwMakeContextCurrent(window);
   glfwSwapInterval(1);

   if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress))
   {
      std::cerr << "Failed to initialize GLAD\n";
      return -1;
   }

   // Коллбэки мыши для вращения и зума
   glfwSetScrollCallback(window, [](GLFWwindow *, double, double yoff)
   {
      if (!ImGui::GetIO().WantCaptureMouse)
         cam.dist = std::clamp(cam.dist - float(yoff) * 0.2f, 0.5f, 15.0f);
   });
   glfwSetMouseButtonCallback(window, [](GLFWwindow *w, int btn, int action, int)
   {
      if (btn == GLFW_MOUSE_BUTTON_LEFT)
      {
         if (action == GLFW_PRESS && !ImGui::GetIO().WantCaptureMouse)
         {
            cam.dragging = true;
            glfwGetCursorPos(w, &cam.lastX, &cam.lastY);
         }
         else if (action == GLFW_RELEASE)
         {
            cam.dragging = false;
         }
      }
   });
   glfwSetCursorPosCallback(window, [](GLFWwindow *, double x, double y)
   {
      if (cam.dragging && !cam.topDown)
      {
         cam.yaw -= float(x - cam.lastX) * 0.008f;
         cam.pitch = std::clamp(cam.pitch + float(y - cam.lastY) * 0.008f, -1.55f, 1.55f);
         cam.lastX = x;
         cam.lastY = y;
      }
   });

   // Инициализация Dear ImGui
   IMGUI_CHECKVERSION();
   ImGui::CreateContext();
   ImGuiIO &io = ImGui::GetIO();
   // Подключаем системный шрифт Windows с кириллицей
   if (std::ifstream("C:/Windows/Fonts/segoeui.ttf").good())
   {
      io.Fonts->AddFontFromFileTTF("C:/Windows/Fonts/segoeui.ttf", 18.0f, nullptr,
         io.Fonts->GetGlyphRangesCyrillic());
   }
   ImGui::StyleColorsDark();
   ImGui_ImplGlfw_InitForOpenGL(window, true);
   ImGui_ImplOpenGL3_Init("#version 330");

   // Загрузка данных УМФ (если файлов нет рядом — грузится тест из курсовой)
   FEMModel model;
   if (!model.load("data/nodes.txt", "data/triangles.txt", "data/solution_layers.txt"))
   {
      std::cout << "Files not found, loading built-in UMF coursework demo.\n";
      model.loadDemoTest();
   }

   GLuint shader = createProgram(VERT_SRC, FRAG_SRC);
   QuadMeshGL mesh;
   mesh.init();
   AxesBoxGL axesBox;
   axesBox.init();

   // Параметры визуализации
   int gridRes = 25;
   int currentLayer = 0;
   float heightScale = 0.6f;
   bool showBox = true;
   bool showAxes = true;
   bool showLabels = true;
   bool showFill = true;
   bool showWireframe = true;
   bool useLighting = true;
   bool playing = false;
   int colorMode = 0; // 0: Jet, 2: Grayscale
   double animTimer = 0.0;
   double lastTime = glfwGetTime();

   QuadGridData gridData = model.buildQuadGrid(gridRes, gridRes, currentLayer);
   mesh.update(gridData, heightScale, float(model.globalUMin), float(model.globalUMax));
   axesBox.update(gridData, heightScale);
   bool dirty = false;

   glEnable(GL_DEPTH_TEST);

   while (!glfwWindowShouldClose(window))
   {
      double now = glfwGetTime();
      double dt = now - lastTime;
      lastTime = now;

      glfwPollEvents();

      if (playing && model.layers.size() > 1)
      {
         animTimer += dt;
         if (animTimer >= 0.08)
         {
            animTimer = 0.0;
            currentLayer = (currentLayer + 1) % (int)model.layers.size();
            dirty = true;
         }
      }

      if (dirty)
      {
         gridData = model.buildQuadGrid(gridRes, gridRes, currentLayer);
         mesh.update(gridData, heightScale, float(model.globalUMin), float(model.globalUMax));
         axesBox.update(gridData, heightScale);
         dirty = false;
      }

      int w, h;
      glfwGetFramebufferSize(window, &w, &h);
      glViewport(0, 0, w, h);
      glClearColor(0.14f, 0.15f, 0.18f, 1.0f);
      glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

      // Матрицы камеры (ось Z вверх, плоскость XY соответствует (r, z))
      float aspect = float(w) / std::max(1, h);
      glm::mat4 view, proj;

      if (cam.topDown)
      {
         view = glm::lookAt(glm::vec3(0.0f, 0.0f, 10.0f),
            glm::vec3(0.0f, 0.0f, 0.0f),
            glm::vec3(0.0f, 1.0f, 0.0f));
         float halfH = cam.dist * 0.45f;
         float halfW = halfH * aspect;
         proj = glm::ortho(-halfW, halfW, -halfH, halfH, 0.05f, 50.0f);
      }
      else
      {
         glm::vec3 eye(
            cam.dist * std::cos(cam.pitch) * std::cos(cam.yaw),
            cam.dist * std::cos(cam.pitch) * std::sin(cam.yaw),
            cam.dist * std::sin(cam.pitch)
         );
         view = glm::lookAt(eye, glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(0.0f, 0.0f, 1.0f));
         proj = glm::perspective(glm::radians(45.0f), aspect, 0.05f, 50.0f);
      }
      glm::mat4 mvp = proj * view;

      glUseProgram(shader);
      glUniformMatrix4fv(glGetUniformLocation(shader, "uMVP"), 1, GL_FALSE, &mvp[0][0]);
      glUniform1f(glGetUniformLocation(shader, "uMin"), float(model.globalUMin));
      glUniform1f(glGetUniformLocation(shader, "uMax"), float(model.globalUMax));
      glUniform1i(glGetUniformLocation(shader, "uUseLighting"), useLighting ? 1 : 0);

      if (showFill)
      {
         glEnable(GL_POLYGON_OFFSET_FILL);
         glPolygonOffset(1.0f, 1.0f);
         glUniform1i(glGetUniformLocation(shader, "uMode"), colorMode);
         mesh.drawFilled();
         glDisable(GL_POLYGON_OFFSET_FILL);
      }

      if (showWireframe)
      {
         glUniform1i(glGetUniformLocation(shader, "uMode"), 1);
         glLineWidth(1.5f);
         mesh.drawQuadWireframe();
      }

      axesBox.draw(mvp, showBox, showAxes);
      if (showAxes && showLabels)
      {
         axesBox.drawLabels(mvp, gridData, model.globalUMin, model.globalUMax, cam.topDown);
      }

      // Интерфейс ImGui
      ImGui_ImplOpenGL3_NewFrame();
      ImGui_ImplGlfw_NewFrame();
      ImGui::NewFrame();

      ImGui::Begin("Настройки визуализации УМФ");
      if (ImGui::SliderInt("Сетка квадов (N x N)", &gridRes, 4, 100)) dirty = true;
      if (ImGui::SliderFloat("Масштаб высоты u", &heightScale, 0.0f, 1.5f)) dirty = true;

      ImGui::Separator();
      ImGui::Checkbox("Заливка поверхности", &showFill);
      ImGui::Checkbox("Сетка квадов (ребра)", &showWireframe);
      ImGui::Checkbox("Освещение", &useLighting);
      ImGui::Checkbox("Габаритный каркас", &showBox);
      ImGui::Checkbox("Оси координат (r, z, u)", &showAxes);

      if (showAxes)
      {
         ImGui::SameLine();
         ImGui::Checkbox("Подписи", &showLabels);
      }

      ImGui::Separator();
      if (ImGui::Button("Сброс камеры (3D)"))
      {
         cam.yaw = -0.8f;
         cam.pitch = 0.6f;
         cam.dist = 2.4f;
         cam.topDown = false;
      }
      ImGui::SameLine();
      if (ImGui::Button(cam.topDown ? "Режим: 2D сверху" : "Вид сверху (2D)"))
      {
         cam.topDown = !cam.topDown;
      }

      const char *modes[] = { "Тепловая карта (Jet)", "Оттенки серого" };
      int modeIdx = (colorMode == 0) ? 0 : 1;
      if (ImGui::Combo("Палитра", &modeIdx, modes, 2))
         colorMode = (modeIdx == 0) ? 0 : 2;

      ImGui::Separator();
      if (model.layers.size() > 1)
      {
         if (ImGui::SliderInt("Временной слой", &currentLayer, 0, (int)model.layers.size() - 1))
            dirty = true;
         ImGui::Text("t = %.4f", model.layers[currentLayer].t);
         if (ImGui::Button(playing ? "Пауза" : "Анимация (Play)"))
            playing = !playing;
      }
      ImGui::Text("Квадов: %d | u in [%.3f, %.3f]",
         mesh.lineIndexCount / 8, gridData.uMin, gridData.uMax);
      ImGui::End();

      ImGui::Render();
      ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

      glfwSwapBuffers(window);
   }

   mesh.destroy();
   axesBox.destroy();
   glDeleteProgram(shader);
   ImGui_ImplOpenGL3_Shutdown();
   ImGui_ImplGlfw_Shutdown();
   ImGui::DestroyContext();
   glfwDestroyWindow(window);
   glfwTerminate();
   return 0;
}