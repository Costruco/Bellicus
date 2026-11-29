#pragma once

#include <SDL2/SDL.h>

#include <string>

#include "Components.hpp"
#include "Map.hpp"
#include "ResourceManager.hpp"

class TileComponent : public Component {
	public:
		ResourceManager::TexturePtr texture;
		SDL_Rect src{};
		SDL_FRect dst{};
		double angle = 0.0;
		SDL_RendererFlip flip = SDL_FLIP_NONE;

		TileComponent() = default;
		TileComponent(int srcx, int srcy, int x, int y, const std::string& path,
			int srcSize = 0, double tileAngle = 0.0, SDL_RendererFlip tileFlip = SDL_FLIP_NONE)
			: angle(tileAngle), flip(tileFlip) {
			texture = ResourceManager::loadTexture(path);
			src.x = srcx;
			src.y = srcy;
			src.w = src.h = (srcSize > 0) ? srcSize : TILE_SIZE;

			dst.x = static_cast<float>(x);
			dst.y = static_cast<float>(y);
			dst.w = dst.h = TILE_SIZE;
		}
		~TileComponent() {
		}

		void draw() override {
			ResourceManager::drawTexture(texture, &src, &dst, angle, nullptr, flip);
		}
};