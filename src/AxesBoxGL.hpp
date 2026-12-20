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
   GLsizei boxVertCount = 0;
   GLsizei axisVertCount = 0;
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
      float maxSide = std::max(sizeR, sizeZ);

      float x0 = -0.5f * sizeR, x1 = 0.5f * sizeR;
      float y0 = -0.5f * sizeZ, y1 = 0.5f * sizeZ;
      float z0 = -0.5f * heightScale, z1 = 0.5f * heightScale;

      float pad = 0.16f * maxSide;
      float arr = 0.045f * maxSide;
      tipR = { x1 + pad, y0, z0 };
      tipZ = { x0, y1 + pad, z0 };
      tipU = { x0, y0, z1 + pad };

      struct LineVert { glm::vec3 pos; glm::vec3 color; };
      std::vector<LineVert> verts;

      auto addLine = [&](glm::vec3 a, glm::vec3 b, glm::vec3 c)
      {
         verts.push_back({ a, c });
         verts.push_back({ b, c });
      };

      // 1. Габаритный каркас (12 ребер = 24 вершины)
      glm::vec3 boxCol(0.48f, 0.52f, 0.60f);
      glm::vec3 p000(x0, y0, z0), p100(x1, y0, z0), p110(x1, y1, z0), p010(x0, y1, z0);
      glm::vec3 p001(x0, y0, z1), p101(x1, y0, z1), p111(x1, y1, z1), p011(x0, y1, z1);

      addLine(p000, p100, boxCol); addLine(p100, p110, boxCol);
      addLine(p110, p010, boxCol); addLine(p010, p000, boxCol);

      addLine(p001, p101, boxCol); addLine(p101, p111, boxCol);
      addLine(p111, p011, boxCol); addLine(p011, p001, boxCol);

      addLine(p000, p001, boxCol); addLine(p100, p101, boxCol);
      addLine(p110, p111, boxCol); addLine(p010, p011, boxCol);

      boxVertCount = (GLsizei)verts.size();

      // 2. Оси координат со стрелками
      glm::vec3 colR(0.95f, 0.32f, 0.32f);
      glm::vec3 colZ(0.30f, 0.90f, 0.42f);
      glm::vec3 colU(0.35f, 0.68f, 1.00f);

      // Ось r
      addLine(p000, tipR, colR);
      addLine(tipR, tipR + glm::vec3(-arr, 0.4f * arr, 0.0f), colR);
      addLine(tipR, tipR + glm::vec3(-arr, -0.4f * arr, 0.0f), colR);

      // Ось z
      addLine(p000, tipZ, colZ);
      addLine(tipZ, tipZ + glm::vec3(0.4f * arr, -arr, 0.0f), colZ);
      addLine(tipZ, tipZ + glm::vec3(-0.4f * arr, -arr, 0.0f), colZ);

      // Ось u
      addLine(p000, tipU, colU);
      addLine(tipU, tipU + glm::vec3(0.4f * arr, 0.0f, -arr), colU);
      addLine(tipU, tipU + glm::vec3(-0.4f * arr, 0.0f, -arr), colU);

      axisVertCount = (GLsizei)verts.size() - boxVertCount;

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

      if (showBox && boxVertCount > 0)
      {
         glLineWidth(1.0f);
         glDrawArrays(GL_LINES, 0, boxVertCount);
      }
      if (showAxes && axisVertCount > 0)
      {
         glLineWidth(2.0f);
         glDrawArrays(GL_LINES, boxVertCount, axisVertCount);
      }
      glBindVertexArray(0);
   }

   void drawLabels(const glm::mat4 &mvp, const QuadGridData &grid,
      double uMin, double uMax, bool topDown) const
   {
      ImDrawList *dl = ImGui::GetBackgroundDrawList();
      ImVec2 disp = ImGui::GetIO().DisplaySize;

      auto putLabel = [&](glm::vec3 worldPos, ImU32 textCol, const char *text)
      {
         glm::vec4 clip = mvp * glm::vec4(worldPos, 1.0f);
         if (clip.w <= 0.001f) return;
         glm::vec3 ndc = glm::vec3(clip) / clip.w;
         if (ndc.z < -1.0f || ndc.z > 1.0f) return;

         float sx = (ndc.x * 0.5f + 0.5f) * disp.x + 6.0f;
         float sy = (0.5f - 0.5f * ndc.y) * disp.y - 10.0f;

         ImVec2 sz = ImGui::CalcTextSize(text);
         dl->AddRectFilled(ImVec2(sx - 5, sy - 2),
            ImVec2(sx + sz.x + 5, sy + sz.y + 2),
            IM_COL32(20, 22, 28, 195), 4.0f);
         dl->AddText(ImVec2(sx, sy), textCol, text);
      };

      char bufR[64], bufZ[64], bufU[64];
      std::snprintf(bufR, sizeof(bufR), "r [%.2f .. %.2f]", grid.rMin, grid.rMax);
      std::snprintf(bufZ, sizeof(bufZ), "z [%.2f .. %.2f]", grid.zMin, grid.zMax);
      std::snprintf(bufU, sizeof(bufU), "u(r,z,t) [%.2f .. %.2f]", uMin, uMax);

      putLabel(tipR, IM_COL32(255, 115, 115, 255), bufR);
      putLabel(tipZ, IM_COL32(115, 245, 135, 255), bufZ);
      if (!topDown)
      {
         putLabel(tipU, IM_COL32(120, 190, 255, 255), bufU);
      }
   }

   void destroy()
   {
      glDeleteBuffers(1, &vbo);
      glDeleteVertexArrays(1, &vao);
      glDeleteProgram(shader);
   }
};