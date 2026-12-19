#pragma once
#include <glad/glad.h>
#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <iostream>

inline GLuint createProgram(const char *vsSrc, const char *fsSrc)
{
   auto compile = [](GLenum type, const char *src)
   {
      GLuint s = glCreateShader(type);
      glShaderSource(s, 1, &src, nullptr);
      glCompileShader(s);
      int ok; glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
      if (!ok)
      {
         char log[512]; glGetShaderInfoLog(s, 512, nullptr, log);
         std::cerr << "Shader error: " << log << "\n";
      }
      return s;
   };
   GLuint vs = compile(GL_VERTEX_SHADER, vsSrc);
   GLuint fs = compile(GL_FRAGMENT_SHADER, fsSrc);
   GLuint prog = glCreateProgram();
   glAttachShader(prog, vs);
   glAttachShader(prog, fs);
   glLinkProgram(prog);
   glDeleteShader(vs);
   glDeleteShader(fs);
   return prog;
}