#include "ExePath.h"

#include <string>
#include <vector>
#include <sys/stat.h>
#include <dirent.h>
#include "ps4_win_compat.h"

static std::string ps4_normalize_slashes(std::string s)
{
	for (char& ch : s) {
		if (ch == '\\') ch = '/';
	}
	return s;
}

static void ensure_menyoo_dirs()
{
	static bool s_done = false;
	if (s_done) return;
	s_done = true;
	const char* dirs[] = {
		"/data/menyooStuff",
		"/data/menyooStuff/Vehicle",
		"/data/menyooStuff/Outfit",
		"/data/menyooStuff/Spooner",
		"/data/menyooStuff/Audio",
		"/data/menyooStuff/Graphics",
		"/data/menyooStuff/Graphics/Speedo",
		"/data/menyooStuff/WeaponsLoadout",
		"/data/menyooStuff/Language"
	};
	for (const char* d : dirs) {
		CreateDirectoryA(d, nullptr);
	}
}

std::string ExePathA(bool lastSlash)
{
	ensure_menyoo_dirs();
	return lastSlash ? std::string("/data/") : std::string("/data");
}

std::wstring ExePathW(bool lastSlash)
{
	return lastSlash ? std::wstring(L"/data/") : std::wstring(L"/data");
}

std::string GetPathffA(Pathff type, bool lastSlash)
{
	ensure_menyoo_dirs();
	static const char* const ffPathArray[] = {
		"",
		"/menyooStuff",
		"/menyooStuff/Vehicle",
		"/menyooStuff/Outfit",
		"/menyooStuff/Spooner",
		"/menyooStuff/Audio",
		"/menyooStuff/Graphics",
		"/menyooStuff/Graphics/Speedo",
		"/menyooStuff/WeaponsLoadout",
		"/menyooStuff/Language"
	};
	size_t loc = static_cast<size_t>(type);
	if (loc >= (sizeof(ffPathArray) / sizeof(ffPathArray[0]))) loc = 1;
	std::string path = std::string("/data") + ffPathArray[loc];
	if (lastSlash) path.push_back('/');
	return path;
}

std::wstring GetPathffW(Pathff type, bool lastSlash)
{
	std::string a = GetPathffA(type, lastSlash);
	return std::wstring(a.begin(), a.end());
}

bool does_file_exist(const std::string& path)
{
	std::string norm = ps4_normalize_slashes(path);
	struct stat buffer;
	return (stat(norm.c_str(), &buffer) == 0);
}

void get_all_filenames_with_extension(const std::string& directory, const std::string& extension, std::vector<std::string>& results, bool withExtension)
{
	std::string dirNorm = ps4_normalize_slashes(directory);
	if (does_file_exist(dirNorm))
	{
		DIR* dir_point = opendir(dirNorm.c_str());
		if (!dir_point) return;
		dirent* entry = readdir(dir_point);
		while (entry)
		{
			std::string fname = entry->d_name;
			if (fname != "." && fname != ".." && !PathIsDirectoryA((dirNorm + "/" + fname).c_str()))
			{
				size_t posOfExt = fname.rfind(extension);
				if (posOfExt != std::string::npos && posOfExt + extension.length() == fname.length())
				{
					if (withExtension)
						results.push_back(fname);
					else
						results.push_back(fname.substr(0, posOfExt));
				}
			}
			entry = readdir(dir_point);
		}
		closedir(dir_point);
	}
}

std::string GetClipboardTextA()
{
	return std::string();
}
