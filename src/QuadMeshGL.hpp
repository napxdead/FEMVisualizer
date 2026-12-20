   #pragma once
#include <glad/glad.h>
#include <glm/glm.hpp>
#include <vector>
#include "FEMData.hpp"

struct Vertex
{
   glm::vec3 pos;      // (r, z, u_scaled)
   glm::vec3 normal;   // для освещения
   float value;        // исходное u для тепловой карты
};

class QuadMeshGL
{
public:
   GLuint vao = 0, vbo = 0, triEbo = 0, lineEbo = 0;
   GLsizei triIndexCount = 0;
   GLsizei lineIndexCount = 0;

   void init()
   {
      glGenVertexArrays(1, &vao);
      glGenBuffers(1, &vbo);
      glGenBuffers(1, &triEbo);
      glGenBuffers(1, &lineEbo);
   }

   void update(const QuadGridData &grid, float heightScale, float uMin, float uMax, bool normalizeCenter = true)
   {
      std::vector<Vertex> verts(grid.nx * grid.nz);

      float rMid = normalizeCenter ? 0.5f * float(grid.rMin + grid.rMax) : 0.0f;
      float zMid = normalizeCenter ? 0.5f * float(grid.zMin + grid.zMax) : 0.0f;

      float uMid = 0.5f * (uMin + uMax);
      float uSpan = std::max(uMax - uMin, 1e-6f);

      auto getPos = [&](int i, int j) -> glm::vec3
      {
         int idx = j * grid.nx + i;
         float x = float(grid.rCoords[i]) - rMid;
         float y = float(grid.zCoords[j]) - zMid;
         float z = ((float(grid.values[idx]) - uMid) / uSpan) * heightScale;
         return { x, y, z };
      };

      // Вершины + приближенные нормали по конечным разностям
      for (int j = 0; j < grid.nz; ++j)
      {
         for (int i = 0; i < grid.nx; ++i)
         {
            int idx = j * grid.nx + i;
            verts[idx].pos = getPos(i, j);
            verts[idx].value = float(grid.values[idx]);

            int il = std::max(0, i - 1), ir = std::min(grid.nx - 1, i + 1);
            int jb = std::max(0, j - 1), jt = std::min(grid.nz - 1, j + 1);
            glm::vec3 dr = getPos(ir, j) - getPos(il, j);
            glm::vec3 dz = getPos(i, jt) - getPos(i, jb);
            glm::vec3 n = glm::cross(dr, dz);
            verts[idx].normal = glm::length(n) > 1e-6f ? glm::normalize(n) : glm::vec3(0, 0, 1);
         }
      }

      std::vector<unsigned int> triIndices;
      std::vector<unsigned int> lineIndices;

      for (int j = 0; j < grid.nz - 1; ++j)
      {
         for (int i = 0; i < grid.nx - 1; ++i)
         {
            unsigned int v00 = j * grid.nx + i;
            unsigned int v10 = j * grid.nx + (i + 1);
            unsigned int v11 = (j + 1) * grid.nx + (i + 1);
            unsigned int v01 = (j + 1) * grid.nx + i;

            // Рисуем квад, только если все 4 его вершины лежат в области Omega
            if (grid.valid[v00] && grid.valid[v10] && grid.valid[v11] && grid.valid[v01])
            {
// Заливка (2 треугольника на 1 квад)
               triIndices.insert(triIndices.end(), { v00, v10, v11, v00, v11, v01 });
               // Контур именно квада (4 ребра без диагонали)
               lineIndices.insert(lineIndices.end(), {
                   v00, v10,
                   v10, v11,
                   v11, v01,
                   v01, v00
                  });
            }
         }
      }

      triIndexCount = (GLsizei)triIndices.size();
      lineIndexCount = (GLsizei)lineIndices.size();

      glBindVertexArray(vao);

      glBindBuffer(GL_ARRAY_BUFFER, vbo);
      glBufferData(GL_ARRAY_BUFFER, verts.size() * sizeof(Vertex), verts.data(), GL_DYNAMIC_DRAW);

      glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void *)offsetof(Vertex, pos));
      glEnableVertexAttribArray(0);
      glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void *)offsetof(Vertex, normal));
      glEnableVertexAttribArray(1);
      glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void *)offsetof(Vertex, value));
      glEnableVertexAttribArray(2);

      glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, triEbo);
      glBufferData(GL_ELEMENT_ARRAY_BUFFER, triIndices.size() * sizeof(unsigned int), triIndices.data(), GL_DYNAMIC_DRAW);

      glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, lineEbo);
      glBufferData(GL_ELEMENT_ARRAY_BUFFER, lineIndices.size() * sizeof(unsigned int), lineIndices.data(), GL_DYNAMIC_DRAW);

      glBindVertexArray(0);
   }

   void drawFilled() const
   {
      if (triIndexCount == 0) return;
      glBindVertexArray(vao);
      glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, triEbo);
      glDrawElements(GL_TRIANGLES, triIndexCount, GL_UNSIGNED_INT, 0);
   }

   void drawQuadWireframe() const
   {
      if (lineIndexCount == 0) return;
      glBindVertexArray(vao);
      glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, lineEbo);
      glDrawElements(GL_LINES, lineIndexCount, GL_UNSIGNED_INT, 0);
   }

   void destroy()
   {
      glDeleteBuffers(1, &vbo);
      glDeleteBuffers(1, &triEbo);
      glDeleteBuffers(1, &lineEbo);
      glDeleteVertexArrays(1, &vao);
   }
};