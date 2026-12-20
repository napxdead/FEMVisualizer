#pragma once
#include <glad/glad.h>
#include <glm/glm.hpp>
#include <imgui.h>
#include <vector>
#include <algorithm>
#include <cstdio>
#include "FEMData.hpp"
#include "Shader.hpp"

class AxesBoxGL
{
public:
   GLuint vao = 0, vbo = 0, shader = 0;
   glm::vec3 tipR{ 0 }, tipZ{ 0 }, tipU{ 0 };

   void init()
   {
      const char *vs = R"(
            #version 330 core
            layout (location = 0) in vec3 aPos;
            layout (location = 1) in vec3 aColor;
            uniform mat4 uMVP;
            out vec3 vColor;
            void main() {
                gl_Position = uMVP * vec4(aPos, 1.0);
                vColor = aColor;
            }
        )";
      const char *fs = R"(
            #version 330 core
            in vec3 vColor;
            out vec4 FragColor;
            void main() {
                FragColor = vec4(vColor, 1.0);
            }
        )";
      shader = createProgram(vs, fs);
      glGenVertexArrays(1, &vao);
      glGenBuffers(1, &vbo);
   }

   void update(const QuadGridData &grid, float heightScale)
   {
      float sizeR = float(grid.rMax - grid.rMin);
      float sizeZ = float(grid.zMax - grid.zMin);

      float x0 = -0.5f * sizeR, x1 = 0.5f * sizeR;
      float y0 = -0.5f * sizeZ, y1 = 0.5f * sizeZ;
      float z0 = -0.5f * heightScale, z1 = 0.5f * heightScale;

      float pad = 0.14f * std::max(sizeR, sizeZ);
      tipR = { x1 + pad, y0, z0 };
      tipZ = { x0, y1 + pad, z0 };
      tipU = { x0, y0, z1 + pad };

      struct LineVert { glm::vec3 pos; glm::vec3 color; };
      std::vector<LineVert> verts;

      glm::vec3 boxCol(0.48f, 0.52f, 0.60f);
      auto addLine = [&](glm::vec3 a, glm::vec3 b, glm::vec3 c)
      {
         verts.push_back({ a, c });
         verts.push_back({ b, c });
      };

      // 12 ребер габаритного каркаса (первые 24 вершины)
      glm::vec3 p000(x0, y0, z0), p100(x1, y0, z0), p110(x1, y1, z0), p010(x0, y1, z0);
      glm::vec3 p001(x0, y0, z1), p101(x1, y0, z1), p111(x1, y1, z1), p011(x0, y1, z1);

      addLine(p000, p100, boxCol); addLine(p100, p110, boxCol);
      addLine(p110, p010, boxCol); addLine(p010, p000, boxCol);

      addLine(p001, p101, boxCol); addLine(p101, p111, boxCol);
      addLine(p111, p011, boxCol); addLine(p011, p001, boxCol);

      addLine(p000, p001, boxCol); addLine(p100, p101, boxCol);
      addLine(p110, p111, boxCol); addLine(p010, p011, boxCol);

      // 3 оси координат (следующие 6 вершин)
      addLine(p000, tipR, { 0.95f, 0.30f, 0.30f }); // r - красная
      addLine(p000, tipZ, { 0.30f, 0.90f, 0.40f }); // z - зеленая
      addLine(p000, tipU, { 0.35f, 0.65f, 1.00f }); // u - синяя

      glBindVertexArray(vao);
      glBindBuffer(GL_ARRAY_BUFFER, vbo);
      glBufferData(GL_ARRAY_BUFFER, verts.size() * sizeof(LineVert), verts.data(), GL_DYNAMIC_DRAW);

      glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(LineVert), (void *)offsetof(LineVert, pos));
      glEnableVertexAttribArray(0);
      glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(LineVert), (void *)offsetof(LineVert, color));
      glEnableVertexAttribArray(1);
      glBindVertexArray(0);
   }

   void draw(const glm::mat4 &mvp, bool showBox, bool showAxes) const
   {
      if (!showBox && !showAxes) return;
      glUseProgram(shader);
      glUniformMatrix4fv(glGetUniformLocation(shader, "uMVP"), 1, GL_FALSE, &mvp[0][0]);
      glBindVertexArray(vao);

      if (showBox)
      {
         glLineWidth(1.0f);
         glDrawArrays(GL_LINES, 0, 24);
      }
      if (showAxes)
      {
         glLineWidth(2.0f);
         glDrawArrays(GL_LINES, 24, 6);
      }
      glBindVertexArray(0);
   }

   void drawLabels(const glm::mat4 &mvp, const QuadGridData &grid,
      double uMin, double uMax, bool topDown) const
   {
      ImDrawList *dl = ImGui::GetBackgroundDrawList();
      ImVec2 disp = ImGui::GetIO().DisplaySize;

      auto putLabel = [&](glm::vec3 worldPos, ImU32 col, const char *text)
      {
         glm::vec4 clip = mvp * glm::vec4(worldPos, 1.0f);
         if (clip.w <= 0.001f) return;
         glm::vec3 ndc = glm::vec3(clip) / clip.w;
         if (ndc.z < -1.0f || ndc.z > 1.0f) return;
         float sx = (ndc.x * 0.5f + 0.5f) * disp.x;
         float sy = (0.5f - 0.5f * ndc.y) * disp.y;
         dl->AddText(ImVec2(sx + 4.0f, sy - 8.0f), col, text);
      };

      char bufR[64], bufZ[64], bufU[64];
      std::snprintf(bufR, sizeof(bufR), "r [%.2f..%.2f]", grid.rMin, grid.rMax);
      std::snprintf(bufZ, sizeof(bufZ), "z [%.2f..%.2f]", grid.zMin, grid.zMax);
      std::snprintf(bufU, sizeof(bufU), "u [%.2f..%.2f]", uMin, uMax);

      putLabel(tipR, IM_COL32(255, 110, 110, 255), bufR);
      putLabel(tipZ, IM_COL32(110, 245, 130, 255), bufZ);
      if (!topDown)
      {
         putLabel(tipU, IM_COL32(120, 185, 255, 255), bufU);
      }
   }

   void destroy()
   {
      glDeleteBuffers(1, &vbo);
      glDeleteVertexArrays(1, &vao);
      glDeleteProgram(shader);
   }
};