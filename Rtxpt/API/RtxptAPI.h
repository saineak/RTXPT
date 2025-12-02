
#pragma once

#include "nvrhi/nvrhi.h"

#if defined(RTXPT_EXPORTS) 
#define RTXPT_API __declspec(dllexport) 
#else 
#define RTXPT_API __declspec(dllimport)
#endif

namespace rtxpt {

	class RtxApplicationImpl;
	class RTXPT_API RtxApplication {
	public:
		RtxApplication();
		~RtxApplication();

		void SetExecutablePath(const char* path);

		int Init(nvrhi::IDevice* device = nullptr);
		
		void UpdateWindowInfo(float dpi, bool visible, bool focus);
		void KeyboardUpdate(int key, int scancode, int action, int mods);
		void KeyboardCharInput(unsigned int unicode, int mods);
		void MousePosUpdate(double xpos, double ypos);
		void MouseButtonUpdate(int button, int action, int mods);
		void MouseScrollUpdate(double xoffset, double yoffset);
 
		void BeginTick();
		void Tick();
		void Render();
		void EndTick();
		bool IsShouldExit();

		void SetFramebuffer(nvrhi::IFramebuffer* framebuffer);

		RtxApplicationImpl* impl = nullptr;
	};

}
