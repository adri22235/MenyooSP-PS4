#include "DxHookIMG.h"

#include "macros.h"
#include "Util/GTAmath.h"
#include "Natives/natives2.h"

namespace DxHookIMG
{
	int DxTexture::globalDrawOrder = -9999;

	bool DxTexture::operator == (const DxTexture& right)
	{
		return (this->id == right.id);
	}
	DxTexture& DxTexture::operator = (const DxTexture& right)
	{
		this->id = right.id;
		return *this;
	}

	DxTexture::DxTexture() : id(0) {}
	DxTexture::DxTexture(int iD) : id(iD) {}
	DxTexture::DxTexture(const std::string&) : id(0) {}

	void DxTexture::Load(const std::string&)
	{
		this->id = 0;
	}

	bool DxTexture::Exists()
	{
		return this->id != 0;
	}

	int& DxTexture::GlobalDrawOrderRef()
	{
		return DxTexture::globalDrawOrder;
	}

	int& DxTexture::ID()
	{
		return this->id;
	}

	void DxTexture::Draw(UINT8, const Vector2&, const Vector2&, float, const RGBA&) {}
	void DxTexture::DrawAdvanced(UINT8, int, int, const Vector2&, const Vector2&, const Vector2&, float, const RGBA&) {}

	DxTexture teleToWpBoxIconKeyboard;
	DxTexture teleToWpBoxIconGamepad;
	void LoadAllMenyooTexturesInit()
	{
		teleToWpBoxIconKeyboard = 0;
		teleToWpBoxIconGamepad = 0;
	}
}
