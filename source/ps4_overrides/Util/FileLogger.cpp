#include "FileLogger.h"

#include <fstream>
#include "ExePath.h"
#include "Menu/MenuConfig.h"
#include "macros.h"

namespace ige
{
	ige::FileLogger menyooLogObject(GetPathffA(Pathff::Main, true) + "menyooLog.txt");
	std::ofstream& myLog = menyooLogObject.myFile;

	FileLogger::FileLogger(std::string fname)
	{
		myFile.open(fname.c_str());
		if (myFile.is_open())
		{
			myFile << "Menyoo " << MENYOO_CURRENT_VER_ << " PS4 Log\n";
			myFile << "Log file created\n\n";
		}
	}

	FileLogger::~FileLogger()
	{
		if (myFile.is_open())
		{
			myFile << "\nLog file closed\n";
			myFile.close();
		}
	}
}

std::ofstream& operator << (std::ofstream& stream, ige::LogType logType)
{
	switch (logType)
	{
	case ige::LogType::LOG_ERROR: stream << "[ERROR] "; break;
	case ige::LogType::LOG_WARNING: stream << "[WARNING] "; break;
	case ige::LogType::LOG_INFO: stream << "[INFO] "; break;
	case ige::LogType::LOG_NORMAL: stream << "[NORMAL] "; break;
	default: break;
	}
	return stream;
}
