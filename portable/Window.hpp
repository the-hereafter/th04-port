#pragma once
#include "Platform.hpp"
#include "Graphics.hpp"
namespace th5w {
class CGameWindow {
public:
 int m_height=480;
 bool Create(int width,int height);
 void Destroy();
};
}
