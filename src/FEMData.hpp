#pragma once
#include <vector>
#include <string>
#include <fstream>
#include <cmath>
#include <algorithm>
#include <limits>

struct FEMNode
{
   double r, z;
};

struct FEMTriangle
{
   int n[6];   // 0,1,2 - вершины; 3,4,5 - середины ребер (0-1, 1-2, 2-0)
   int region;
};

struct TimeLayer
{
   double t;
   std::vector<double> q;
};

struct QuadGridData
{
   int nx = 0, nz = 0;               // кол-во узлов сетки по r и z
   std::vector<double> rCoords;      // координаты по r (размер nx)
   std::vector<double> zCoords;      // координаты по z (размер nz)
   std::vector<double> values;       // значения u[iz * nx + ir]
   std::vector<bool> valid;          // попадает ли узел внутрь области Omega
   double rMin = 0, rMax = 1;
   double zMin = 0, zMax = 1;
   double uMin = 0, uMax = 1;
};

class FEMModel
{
public:
   std::vector<FEMNode> nodes;
   std::vector<FEMTriangle> triangles;
   std::vector<TimeLayer> layers;
   double globalUMin = 0.0, globalUMax = 1.0;

   void computeGlobalRange()
   {
      globalUMin = std::numeric_limits<double>::max();
      globalUMax = std::numeric_limits<double>::lowest();
      for (const auto &layer : layers)
      {
         for (double val : layer.q)
         {
            globalUMin = std::min(globalUMin, val);
            globalUMax = std::max(globalUMax, val);
         }
      }
      if (globalUMax - globalUMin < 1e-12) globalUMax = globalUMin + 1.0;
   }

   bool load(const std::string &nodesPath, const std::string &triPath, const std::string &solPath)
   {
      std::ifstream fn(nodesPath);
      if (!fn) return false;
      int nCount; fn >> nCount;
      nodes.resize(nCount);
      for (int i = 0; i < nCount; ++i) fn >> nodes[i].r >> nodes[i].z;

      std::ifstream ft(triPath);
      if (!ft) return false;
      int mCount; ft >> mCount;
      triangles.resize(mCount);
      for (int i = 0; i < mCount; ++i)
      {
         for (int j = 0; j < 6; ++j) ft >> triangles[i].n[j];
         ft >> triangles[i].region;
      }

      std::ifstream fs(solPath);
      if (!fs) return false;
      int kLayers, qSize;
      fs >> kLayers >> qSize;
      layers.resize(kLayers);
      for (int k = 0; k < kLayers; ++k)
      {
         fs >> layers[k].t;
         layers[k].q.resize(qSize);
         for (int i = 0; i < qSize; ++i) fs >> layers[k].q[i];
      }
      computeGlobalRange();
      return !layers.empty();

      globalUMin = std::numeric_limits<double>::max();
      globalUMax = std::numeric_limits<double>::lowest();
      for (const auto &layer : layers)
      {
         for (double val : layer.q)
         {
            globalUMin = std::min(globalUMin, val);
            globalUMax = std::max(globalUMax, val);
         }
      }
      if (globalUMax - globalUMin < 1e-12) globalUMax = globalUMin + 1.0;
   }

   // Демо-данные из теста твоей курсовой (u = r^2 + z^2 + t, 2 треугольника),
   // чтобы программа запускалась сразу без файлов
   void loadDemoTest()
   {
      nodes = {
          { 0.0, 0.0 },{ 1.0, 0.0 },{ 1.0, 1.0 },{ 0.0, 1.0 },
          { 0.5, 0.0 },{ 1.0, 0.5 },{ 0.5, 1.0 },{ 0.0, 0.5 },{ 0.5, 0.5 }
      };
      triangles = {
          { { 0, 1, 2, 4, 5, 8 }, 1 },
          { { 0, 2, 3, 8, 6, 7 }, 1 }
      };
      layers.clear();
      for (int k = 0; k <= 20; ++k)
      {
         double t = k * 0.05;
         TimeLayer layer;
         layer.t = t;
         for (const auto &nd : nodes)
            layer.q.push_back(nd.r * nd.r + nd.z * nd.z + t);
         layers.push_back(layer);
      }
      computeGlobalRange();
   }

   // Вычисление u(r, z) на заданном временном слое через квадратичный базис МКЭ
   bool evaluateAt(double r, double z, int layerIdx, double &outU) const
   {
      if (layerIdx < 0 || layerIdx >= (int)layers.size()) return false;
      const auto &q = layers[layerIdx].q;
      constexpr double EPS = -1e-7;

      for (const auto &tr : triangles)
      {
         double r0 = nodes[tr.n[0]].r, z0 = nodes[tr.n[0]].z;
         double r1 = nodes[tr.n[1]].r, z1 = nodes[tr.n[1]].z;
         double r2 = nodes[tr.n[2]].r, z2 = nodes[tr.n[2]].z;

         double detJ = (r1 - r0) * (z2 - z0) - (r2 - r0) * (z1 - z0);
         if (std::fabs(detJ) < 1e-15) continue;

         double L2 = ((r - r0) * (z2 - z0) - (r2 - r0) * (z - z0)) / detJ;
         double L3 = ((r1 - r0) * (z - z0) - (r - r0) * (z1 - z0)) / detJ;
         double L1 = 1.0 - L2 - L3;

         if (L1 >= EPS && L2 >= EPS && L3 >= EPS)
         {
            double N[6] = {
                L1 * (2.0 * L1 - 1.0),
                L2 * (2.0 * L2 - 1.0),
                L3 * (2.0 * L3 - 1.0),
                4.0 * L1 * L2,
                4.0 * L2 * L3,
                4.0 * L3 * L1
            };
            double val = 0.0;
            for (int i = 0; i < 6; ++i) val += q[tr.n[i]] * N[i];
            outU = val;
            return true;
         }
      }
      return false;
   }

   // Построение регулярной сетки квадов с разрешением (cellsR x cellsZ)
   QuadGridData buildQuadGrid(int cellsR, int cellsZ, int layerIdx) const
   {
      QuadGridData grid;
      grid.nx = cellsR + 1;
      grid.nz = cellsZ + 1;

      grid.rMin = grid.zMin = std::numeric_limits<double>::max();
      grid.rMax = grid.zMax = std::numeric_limits<double>::lowest();
      for (const auto &nd : nodes)
      {
         grid.rMin = std::min(grid.rMin, nd.r);
         grid.rMax = std::max(grid.rMax, nd.r);
         grid.zMin = std::min(grid.zMin, nd.z);
         grid.zMax = std::max(grid.zMax, nd.z);
      }

      grid.rCoords.resize(grid.nx);
      grid.zCoords.resize(grid.nz);
      for (int i = 0; i < grid.nx; ++i)
         grid.rCoords[i] = grid.rMin + (grid.rMax - grid.rMin) * i / cellsR;
      for (int j = 0; j < grid.nz; ++j)
         grid.zCoords[j] = grid.zMin + (grid.zMax - grid.zMin) * j / cellsZ;

      grid.values.assign(grid.nx * grid.nz, 0.0);
      grid.valid.assign(grid.nx * grid.nz, false);

      grid.uMin = std::numeric_limits<double>::max();
      grid.uMax = std::numeric_limits<double>::lowest();

      for (int j = 0; j < grid.nz; ++j)
      {
         for (int i = 0; i < grid.nx; ++i)
         {
            int idx = j * grid.nx + i;
            double val = 0.0;
            if (evaluateAt(grid.rCoords[i], grid.zCoords[j], layerIdx, val))
            {
               grid.valid[idx] = true;
               grid.values[idx] = val;
               grid.uMin = std::min(grid.uMin, val);
               grid.uMax = std::max(grid.uMax, val);
            }
         }
      }
      if (grid.uMax - grid.uMin < 1e-12) grid.uMax = grid.uMin + 1.0;
      return grid;
   }
};