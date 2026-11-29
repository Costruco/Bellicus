#pragma once

#include <SDL2/SDL.h>

#include <cstddef>
#include <string>
#include <vector>

#include "Camera.hpp"

class ColliderComponent;
class Manager;

extern Manager manager;

enum GroupLabels : std::size_t {
	groupMap,
	groupGround,
	groupPlayers,
	groupEnemies,
	groupProjectiles,
	groupParticles,
	groupColliders,
	groupUI
};

class Game {
	private:
		int updateCounter;
		bool isRunning;
		SDL_Window * win;
		
	public:
		static SDL_Renderer * ren;
		static SDL_Event evt;
		static std::vector<ColliderComponent*> colliders;
		static const Uint8* keystate;
		static Camera camera;
		static SDL_Texture * canva;

		static int WINDOW_WIDTH;
		static int WINDOW_HEIGHT;
		static float renderScale;
		SDL_Rect viewport{};
		
		Game();
		~Game();
		
		void init(const char * title, int xpos, int ypos, int width, int height, bool fullscreen);
		
		void handleEvents();
		void update();
		void render();
		void clean();
		
		bool running();
		
		static void addTile(int srcx, int srcy, int xpos, int ypos);
		static void addTile(int srcx, int srcy, int xpos, int ypos, const std::string& tileMapPath,
			int srcSize = 0, double angle = 0.0, SDL_RendererFlip flip = SDL_FLIP_NONE);
};