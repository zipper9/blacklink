/*
 * Copyright (C) 2011-2013 AirDC++ Project
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 */

#include "stdafx.h"
#include "Players.h"
#include "../client/Text.h"
#include "../client/Util.h"
#include "../client/PathUtil.h"
#include "../client/FormatUtil.h"
#include "../client/ParamExpander.h"
#include "../client/SettingsManager.h"
#include "../client/File.h"
#include "../client/ShareManager.h"
#include "../client/StrUtil.h"
#include "WinUtil.h"
#include "ConfUI.h"

#include "iTunesCOMInterface.h"
#include "WMPlayerRemoteApi.h"
#include "Winamp.h"
#include "JAControl.h"
#include "QCDCtrlMsgs.h"

#include <control.h>
#include <strmif.h> // error with missing ddraw.h, get it from MS DirectX SDK

static string getMagnetByPath(const string& file)
{
	string outFilename;
	TTHValue outTTH;
	int64_t outSize = 0;
	if (ShareManager::getInstance()->findByRealPath(file, &outTTH, &outFilename,  &outSize))
		return Util::getMagnet(outTTH, outFilename, outSize);
	return Util::emptyString;
}

static string formatParams(int setting, const StringMap& params)
{
	const auto* ss = SettingsManager::instance.getUiSettings();
	return Util::formatParams(ss->getString(setting), params, false);
}

static string bstrToString(const BSTR bs)
{
	size_t len = *(const uint32_t*)(bs - 2) / 2;
	string tmp;
	return Text::wideToUtf8(bs, len, tmp);
}

// This is GPLed, and copyright (mostly) my anonymous friend
// - Todd Pederzani
string Players::getItunesSpam(HWND playerWnd /*= NULL*/)
{
	// If it's not running don't even bother...
	if (playerWnd != NULL)
	{
		// Pointer
		IiTunes *iITunes;

		// Load COM library
		CoInitialize(NULL);

		// Others
		StringMap params;

		// note - CLSID_iTunesApp and IID_IiTunes are defined in iTunesCOMInterface_i.c
		//Create an instance of the top-level object.  iITunes is an interface pointer to IiTunes.  (weird capitalization, but that's how Apple did it)
		if (SUCCEEDED(::CoCreateInstance(CLSID_iTunesApp, NULL, CLSCTX_LOCAL_SERVER, IID_IiTunes, (PVOID *)&iITunes)))
		{
			long length = 0, elapsed;

			//pTrack is a pointer to the track.  This gets passed to other functions to get track data.  wasTrack lets you check if the track was grabbed.
			IITTrack *pTrack = nullptr;
			//Sanity check -- should never fail if CoCreateInstance succeeded.  You may want to use this for debug output if it does ever fail.
			if (SUCCEEDED(iITunes->get_CurrentTrack(&pTrack)) && pTrack)
			{
				//Get album
				BSTR album = nullptr;
				pTrack->get_Album(&album);
				if (album)
				{
					params["album"] = bstrToString(album);
					SysFreeString(album);
				}

				//Same for artist
				BSTR artist = nullptr;
				pTrack->get_Artist(&artist);
				if (artist)
				{
					params["artist"] = bstrToString(artist);
					SysFreeString(artist);
				}

				//Track name (get_Name is inherited from IITObject, of which IITTrack is derived)
				BSTR name = nullptr;
				pTrack->get_Name(&name);
				if (name)
				{
					params["title"] = bstrToString(name);
					SysFreeString(name);
				}

				// Genre
				BSTR genre = nullptr;
				pTrack->get_Genre(&genre);
				if (genre)
				{
					params["genre"] = bstrToString(genre);
					SysFreeString(genre);
				}

				//Total song time
				pTrack->get_Duration(&length);
				if (length > 0)
					params["length"] = Util::formatSeconds(length);    // <--- once more with feeling

				//Bitrate
				long bitrate = 0;
				pTrack->get_BitRate(&bitrate);
				if (bitrate > 0)
					params["bitrate"] = Util::toString(bitrate) + "kbps";    //<--- I'm not gonna play those games.  Mind games.  Board games.  I'm like, come on fhqugads...

				//Frequency
				long frequency = 0;
				pTrack->get_SampleRate(&frequency);
				if (frequency > 0)
					params["frequency"] = Util::toString(frequency / 1000) + "kHz";

				//Year
				long year = 0;
				pTrack->get_Year(&year);
				if (year > 0)
					params["year"] = Util::toString(year);

				//Size
				long size = 0;
				pTrack->get_Size(&size);
				if (size > 0)
					params["size"] = Util::formatBytes(int64_t(size));

				pTrack->Release();
				pTrack = nullptr;
			}

			//Player status (stopped, playing, FF, rewind)
			ITPlayerState pStatus;
			iITunes->get_PlayerState(&pStatus);
			if (pStatus == ITPlayerStateStopped)
				params["state"] = "stopped";
			else if (pStatus == ITPlayerStatePlaying)
				params["state"] = "playing";

			//Player position (in seconds, you'll want to convert for your output)
			iITunes->get_PlayerPosition(&elapsed);
			if (elapsed > 0)
			{
				params["elapsed"] = Util::formatSeconds(elapsed);
				int intPercent;
				if (length > 0)
				{
					intPercent = elapsed * 100 / length;
				}
				else
				{
					length = 0;
					intPercent = 0;
				}
				params["percent"] = Util::toString(intPercent) + '%';
				int numFront = min(max(intPercent / 10, 0), 10),
				    numBack = min(max(10 - 1 - numFront, 0), 10);
				string inFront = string(numFront, '-'),
				       inBack = string(numBack, '-');
				params["bar"] = '[' + inFront + '|' + inBack + ']';
			}

			//iTunes version
			BSTR version = nullptr;
			iITunes->get_Version(&version);
			if (version)
			{
				params["version"] = bstrToString(version);
				SysFreeString(version);
			}

			iITunes->Release();
			iITunes = nullptr;
		}

		//unload COM library -- this is also essential to prevent leaks and to keep it working the next time.
		CoUninitialize();

		// If there is something in title, we have at least partly succeeded
		if (!params["title"].empty())
			return formatParams(Conf::ITUNES_FORMAT, params);
		return "no_media";
	}
	else
	{
		return "";
	}
}

// mpc = mplayerc = MediaPlayer Classic
// liberally inspired (copied with changes) by the GPLed application mpcinfo by Gabest
string Players::getMPCSpam()
{
	StringMap params;
	bool success = false;
	CComPtr<IRunningObjectTable> pROT;
	CComPtr<IEnumMoniker> pEM;
	CComQIPtr<IFilterGraph> pFG;
	if (SUCCEEDED(GetRunningObjectTable(0, &pROT)) && SUCCEEDED(pROT->EnumRunning(&pEM)))
	{
		CComPtr<IBindCtx> pBindCtx;
		if (SUCCEEDED(CreateBindCtx(0, &pBindCtx)))
			for (CComPtr<IMoniker> pMoniker; SUCCEEDED(pEM->Next(1, &pMoniker, nullptr)); pMoniker = nullptr)
			{
				if (!pMoniker)
					break;
				LPOLESTR pDispName = nullptr;
				if (FAILED(pMoniker->GetDisplayName(pBindCtx, NULL, &pDispName)))
					continue;
				bool isMPC = wcsstr(pDispName, L"(MPC)") || wcsstr(pDispName, L"(MPC-HC)");
				CoTaskMemFree(pDispName);
				if (!isMPC)
					continue;
				CComPtr<IUnknown> pUnk;
				HRESULT hr = pROT->GetObject(pMoniker, &pUnk);
				if (FAILED(hr))
					continue;
				pFG = pUnk;
				// The QueryInterface call may fail if proppage.dll is not registered.
				// This can be solved with "regsvr32 proppage.dll" (where the dll is found in Windows Kits)
				if (pFG)
				{
					success = true;
					break;
				}
			}

		if (success)
		{
			// file routine (contains size routine)
			CComPtr<IEnumFilters> pEF;
			if (SUCCEEDED(pFG->EnumFilters(&pEF)))
			{
				// from the file routine
				ULONG cFetched = 0;
				for (CComPtr<IBaseFilter> pBF; SUCCEEDED(pEF->Next(1, &pBF, &cFetched)); pBF = NULL)
				{
					if (CComQIPtr<IFileSourceFilter> pFSF = (CComQIPtr<IFileSourceFilter>) pBF)
					{
						LPOLESTR pFileName = nullptr;
						AM_MEDIA_TYPE mt;
						if (SUCCEEDED(pFSF->GetCurFile(&pFileName, &mt)))
						{
							// second parameter is a AM_MEDIA_TYPE structure, which contains codec info
							string filepath = Text::wideToUtf8(pFileName);
							string filename = Util::getFileName(filepath);
							params["filepath"] = filepath;
							params["filename"] = filename;
							string title = filename; // TODO: add filenameToTitle function
							size_t pos = title.rfind('.');
							if (pos != string::npos && title.length() - pos < 6)
								title.erase(pos);
							params["title"] = title;
							params["size"] = Util::formatBytes(File::getSize(filepath));

							const auto* ss = SettingsManager::instance.getUiSettings();
							if (ss->getBool(Conf::USE_MAGNETS_IN_PLAYERS_SPAM))
							{
								string magnet = getMagnetByPath(filepath);
								params["magnet"] = magnet;
							}

							CoTaskMemFree(pFileName);
							// alternative to FreeMediaType(mt)
							// provided by MSDN DirectX 9 help page for FreeMediaType
							if (mt.cbFormat != 0)
							{
								CoTaskMemFree(mt.pbFormat);
								mt.cbFormat = 0;
								mt.pbFormat = nullptr;
							}
							if (mt.pUnk)
							{
								mt.pUnk->Release();
								mt.pUnk = nullptr;
							}
							// end provided by MSDN
							break;
						}
					}
				}
			}

			// paused / stopped / running?
			CComQIPtr<IMediaControl> pMC;
			OAFilterState fs = 0;
			int state = 0;
			if ((pMC = pFG) && SUCCEEDED(pMC->GetState(0, &fs)))
			{
				switch (fs)
				{
					case State_Running:
						params["state"] = "playing";
						state = 1;
						break;
					case State_Paused:
						params["state"] = "paused";
						state = 3;
						break;
					case State_Stopped:
						params["state"] = "stopped";
						state = 0;
				};
			}

			// position routine
			CComQIPtr<IMediaSeeking> pMS = (CComQIPtr<IMediaSeeking>) pFG;
			REFERENCE_TIME pos = 0, dur = 0;
			if (SUCCEEDED(pMS->GetCurrentPosition(&pos)) && SUCCEEDED(pMS->GetDuration(&dur)))
			{
				params["elapsed"] = Util::formatSeconds(pos / 10000000);
				params["length"] = Util::formatSeconds(dur / 10000000);
				int intPercent = 0;
				if (dur != 0)
					intPercent = (int)(pos * 100 / dur);
				params["percent"] = Util::toString(intPercent) + '%';
				int numFront = min(max(intPercent / 10, 0), 10),
				    numBack = min(max(10 - 1 - numFront, 0), 10);
				string inFront = string(numFront, '-'),
				       inBack = string(numBack, '-');
				params["bar"] = '[' + inFront + (state ? '|' : '-') + inBack + ']';
			}
			/*
			*   "+me watches: %[filename] (%[elapsed]/%[length]) Size: %[size]"
			*   from mpcinfo.txt
			*   "+me is playing %[filename] %[size] (%[elapsed]/%[length]) Media Player Classic %[version]"
			*   from http://www.faireal.net/articles/6/25/
			*/
		}
	}

	if (success)
		return formatParams(Conf::MPLAYERC_FORMAT, params);
	return Util::emptyString;
}

// This works for WMP 9+, but it's little slow, but hey we're talking about an MS app here, so what can you expect from the remote support for it...
string Players::getWMPSpam(HWND playerWnd /*= NULL*/, HWND g_mainWnd /*= NULL*/)
{
	// If it's not running don't even bother...
	if (playerWnd != NULL)
	{
		// Load COM
		CoInitialize(NULL);

		// Pointers
		CComPtr<IWMPPlayer>                 Player;
		CComPtr<IAxWinHostWindow>           Host;
		CComPtr<IObjectWithSite>            HostObj;
		CComObject<WMPlayerRemoteApi>       *WMPlayerRemoteApiCtrl = nullptr;

		// Other
		CAxWindow *DummyWnd = nullptr;
		StringMap params;

		// Create hidden window to host the control (if there just was other way to do this... as CoCreateInstance has no access to the current running instance)
		AtlAxWinInit();
		DummyWnd = new CAxWindow();
		DummyWnd->Create(g_mainWnd, NULL, NULL, WS_CHILD | WS_CAPTION | WS_MAXIMIZEBOX | WS_MINIMIZEBOX | WS_SIZEBOX | WS_SYSMENU);
		HRESULT hresult = ::IsWindow(DummyWnd->m_hWnd) ? S_OK : E_FAIL;

		// Set WMPlayerRemoteApi
		if (SUCCEEDED(hresult))
		{
			hresult = DummyWnd->QueryHost(IID_IObjectWithSite, (void **) & HostObj);
			hresult = HostObj.p ? hresult : E_FAIL;

			if (SUCCEEDED(hresult))
			{
				hresult = CComObject<WMPlayerRemoteApi>::CreateInstance(&WMPlayerRemoteApiCtrl);
				if (!WMPlayerRemoteApiCtrl)
					hresult = E_POINTER;
			}
			if (SUCCEEDED(hresult))
				hresult = HostObj->SetSite((IWMPRemoteMediaServices *)WMPlayerRemoteApiCtrl);
		}

		if (SUCCEEDED(hresult))
		{
			hresult = DummyWnd->QueryHost(&Host);
			hresult = Host.p ? hresult : E_FAIL;
		}

		// Create WMP Control
		if (SUCCEEDED(hresult))
		{
			hresult = Host->CreateControl(CComBSTR(L"{6BF52A52-394A-11d3-B153-00C04F79FAA6}"), DummyWnd->m_hWnd, 0);
		}

		// Now we can finally start to interact with WMP, after we successfully get the "Player"
		if (SUCCEEDED(hresult))
		{
			hresult = DummyWnd->QueryControl(&Player);
			hresult = Player.p ? hresult : E_FAIL;
		}

		// We've got this far now the grande finale, get the metadata :)
		if (SUCCEEDED(hresult))
		{
			CComPtr<IWMPMedia>      Media;
			CComPtr<IWMPControls>   Controls;

			if (SUCCEEDED(Player->get_currentMedia(&Media)) && Media.p)
			{
				Player->get_controls(&Controls);

				// Windows Media Player version
				BSTR bstrWMPVer = nullptr;
				Player->get_versionInfo(&bstrWMPVer);
				if (bstrWMPVer)
				{
					string version = bstrToString(bstrWMPVer);
					params["fullversion"] = version;
					auto pos = version.find('.');
					if (pos != string::npos)
						version.erase(pos);
					params["version"] = version;
					SysFreeString(bstrWMPVer);
				}

				// Pre-formatted status message from Windows Media Player
				BSTR bstrWMPStatus = nullptr;
				Player->get_status(&bstrWMPStatus);
				if (bstrWMPStatus)
				{
					params["status"] = bstrToString(bstrWMPStatus);
					SysFreeString(bstrWMPStatus);
				}

				// Name of the currently playing media
				BSTR bstrMediaName = nullptr;
				Media->get_name(&bstrMediaName);
				if (bstrMediaName)
				{
					params["title"] = bstrToString(bstrMediaName);
					SysFreeString(bstrMediaName);
				}

				BSTR bstrMediaURL = nullptr;
				Media->get_sourceURL(&bstrMediaURL);
				if (bstrMediaURL)
				{
					params["filepath"] = bstrToString(bstrMediaURL);
					SysFreeString(bstrMediaURL);
				}

				const auto* ss = SettingsManager::instance.getUiSettings();
				if (ss->getBool(Conf::USE_MAGNETS_IN_PLAYERS_SPAM))
				{
					string magnet = getMagnetByPath(params["filepath"]);
					params["magnet"] = magnet;
				}

				// How much the user has already played
				// I know this is later duplicated with get_currentPosition() for percent and bar, but for some reason it's overall faster this way
				BSTR bstrMediaPosition = nullptr;
				Controls->get_currentPositionString(&bstrMediaPosition);
				if (bstrMediaPosition)
				{
					params["elapsed"] = bstrToString(bstrMediaPosition);
					SysFreeString(bstrMediaPosition);
				}

				// Full duratiuon of the media
				// I know this is later duplicated with get_duration() for percent and bar, but for some reason it's overall faster this way
				BSTR bstrMediaDuration = nullptr;
				Media->get_durationString(&bstrMediaDuration);
				if (bstrMediaDuration)
				{
					params["length"] = bstrToString(bstrMediaDuration);
					SysFreeString(bstrMediaDuration);
				}

				// Name of the artist (use Author as secondary choice)
				BSTR bstrArtistName = nullptr;
				Media->getItemInfo(CComBSTR(_T("WM/AlbumArtist")), &bstrArtistName);
				if (bstrArtistName)
				{
					params["artist"] = bstrToString(bstrArtistName);
					SysFreeString(bstrArtistName);
				}
				else
				{
					Media->getItemInfo(CComBSTR(_T("Author")), &bstrArtistName);
					if (bstrArtistName)
					{
						params["artist"] = bstrToString(bstrArtistName);
						SysFreeString(bstrArtistName);
					}
				}

				// Name of the album
				BSTR bstrAlbumTitle = nullptr;
				Media->getItemInfo(CComBSTR(_T("WM/AlbumTitle")), &bstrAlbumTitle);
				if (bstrAlbumTitle)
				{
					params["album"] = bstrToString(bstrAlbumTitle);
					SysFreeString(bstrAlbumTitle);
				}

				// Genre of the media
				BSTR bstrMediaGen = nullptr;
				Media->getItemInfo(CComBSTR(_T("WM/Genre")), &bstrMediaGen);
				if (bstrMediaGen)
				{
					params["genre"] = bstrToString(bstrMediaGen);
					SysFreeString(bstrMediaGen);
				}

				// Year of publiciation
				BSTR bstrMediaYear = nullptr;
				Media->getItemInfo(CComBSTR(_T("WM/Year")), &bstrMediaYear);
				if (bstrMediaYear)
				{
					params["year"] = bstrToString(bstrMediaYear);
					SysFreeString(bstrMediaYear);
				}
				else
				{
					Media->getItemInfo(CComBSTR(_T("ReleaseDateYear")), &bstrMediaYear);
					if (bstrMediaYear)
					{
						params["year"] = bstrToString(bstrMediaYear);
						SysFreeString(bstrMediaYear);
					}
				}

				// Bitrate, displayed as Windows Media Player displays it
				BSTR bstrMediaBitrate = nullptr;
				Media->getItemInfo(CComBSTR(_T("Bitrate")), &bstrMediaBitrate);
				if (bstrMediaBitrate)
				{
					double BitrateAsKbps = Util::toDouble(bstrToString(bstrMediaBitrate)) / 1000;
					params["bitrate"] = Util::toString(int(BitrateAsKbps)) + "kbps";
					SysFreeString(bstrMediaBitrate);
				}

				// Size of the file
				BSTR bstrMediaSize = nullptr;
				Media->getItemInfo(CComBSTR(_T("Size")), &bstrMediaSize);
				if (bstrMediaSize)
				{
					params["size"] = Util::formatBytes(Util::toInt64(bstrMediaSize));
					SysFreeString(bstrMediaSize);
				}

				// Users rating for this media
				CComBSTR bstrUserRating;
				Media->getItemInfo(CComBSTR(_T("UserRating")), &bstrUserRating);
				if (bstrUserRating.Length() != 0)
				{
					if (bstrUserRating == "0")
					{
						params["rating"] = "unrated";
					}
					else if (bstrUserRating == "1")
					{
						params["rating"] = "*";
					}
					else if (bstrUserRating == "25")
					{
						params["rating"] = "* *";
					}
					else if (bstrUserRating == "50")
					{
						params["rating"] = "* * *";
					}
					else if (bstrUserRating == "75")
					{
						params["rating"] = "* * * *";
					}
					else if (bstrUserRating == "99")
					{
						params["rating"] = "* * * * *";
					}
					else
					{
						params["rating"] = Util::emptyString;
					}
				}

				// Bar & percent
				double elapsed = 0;
				double length = 0;
				Controls->get_currentPosition(&elapsed);
				Media->get_duration(&length);//TODO: on WMP 12 may be 0.01, need fix
				if (elapsed > 0 && length >= elapsed)
				{
					int intPercent;
					if (int(length) > 0)
					{
						intPercent = int(elapsed * 100.0 / length);
					}
					else
					{
						length = 0;
						intPercent = 0;
					}
					params["percent"] = Util::toString(intPercent) + '%';
					int numFront = min(max(intPercent / 10, 0), 10),
					    numBack = min(max(10 - 1 - numFront, 0), 10);
					string inFront = string(numFront, '-'),
					       inBack = string(numBack, '-');
					params["bar"] = '[' + inFront + (elapsed > 0 ? '|' : '-') + inBack + ']';
				}
				else
				{
					params["percent"] = "0%";
					params["bar"] = "[|---------]";
				}
			}
		}

		// Release WMPlayerRemoteApi, if it's there
		if (WMPlayerRemoteApiCtrl)
		{
			WMPlayerRemoteApiCtrl->Release();
			WMPlayerRemoteApiCtrl = nullptr;
		}
		// Destroy the hoster window, and unload COM
		DummyWnd->DestroyWindow();
		delete DummyWnd;
		CoUninitialize();

		// If there is something in title, we have at least partly succeeded
		if (!params["title"].empty())
			return formatParams(Conf::WMP_FORMAT, params);
		return "no_media";
	}
	return Util::emptyString;
}

string Players::getWinampSpam(HWND playerWnd, int playerType)
{
	// playerType : 0 - WinAmp, 1 - QCD/QMP
	if (playerWnd)
	{
		const auto* ss = SettingsManager::instance.getUiSettings();
		StringMap params;
		int majorVersion, minorVersion;
		string version;
		if (playerType == 1)
		{
			string buildVersion = Util::toString(SendMessage(playerWnd, WM_QCD_GETVERSION, 0, 1));
			int waVersion = SendMessage(playerWnd, WM_QCD_GETVERSION, 0, 0);
			majorVersion = waVersion >> 16;
			//  majorVersion = (DWORD)(HIBYTE(LOWORD(waVersion)));
			minorVersion = (DWORD)(LOBYTE(LOWORD(waVersion)));

			//wchar_buf_length = SendMessage(playerWnd, WM_QCD_GETGENRE, wchar_buf, MAX_PATH);
			//params["genre"] =

			version = Util::toString(majorVersion) + "." + Util::toString(minorVersion);
			if (majorVersion > 4)
				version += "." + buildVersion;
			if (FindWindow(_T("Winamp v1.x"), NULL))
				playerWnd = FindWindow(_T("Winamp v1.x"), NULL);
		}
		else
		{
			int waVersion = SendMessage(playerWnd, WM_USER, 0, IPC_GETVERSION);
			majorVersion = waVersion >> 12;
			if (((waVersion & 0x00F0) >> 4) == 0)
			{
				minorVersion = ((waVersion & 0x0f00) >> 8) * 10 + (waVersion & 0x000f);
			}
			else
			{
				minorVersion = ((waVersion & 0x00f0) >> 4) * 10 + (waVersion & 0x000f);
			}
			version = Util::toString(majorVersion) + "." + Util::toString(minorVersion);
		}
		params["version"] = version;
		int state = SendMessage(playerWnd, WM_USER, 0, IPC_ISPLAYING);
		switch (state)
		{
			case 0:
				params["state"] = "stopped";
				break;
			case 1:
				params["state"] = "playing";
				break;
			case 3:
				params["state"] = "paused";
		};
		tstring title;
		WinUtil::getWindowText(playerWnd, title);
		params["rawtitle"] = Text::fromT(title);
#if defined (SSA_NEW_WINAMP_PROC_FOR_TITLE_AND_FILENAME)
		// [+] SSA
		const int idx = SendMessage(playerWnd, WM_WA_IPC, 0, IPC_GETLISTPOS);
		if (idx >= 0)
		{
			DWORD winampHandle = 0;
			GetWindowThreadProcessId(playerWnd, &winampHandle);
			HANDLE hWinamp = OpenProcess(PROCESS_ALL_ACCESS, false, winampHandle);
			char name[MAX_PATH];
			name[0] = 0;
			SIZE_T name_len = 0;
			LPCVOID lpFileName = (LPCVOID)SendMessage(playerWnd, WM_USER, idx, IPC_GETPLAYLISTFILE);
			if (lpFileName)
				ReadProcessMemory(hWinamp, lpFileName, name, MAX_PATH, &name_len);
			char realtitle[MAX_PATH];
			realtitle[0] = 0;
			SIZE_T title_len = 0;
			LPCVOID lpFileTitle = (LPCVOID)SendMessage(playerWnd, WM_USER, idx, IPC_GETPLAYLISTTITLE);
			if (lpFileTitle)
				ReadProcessMemory(hWinamp, lpFileTitle, realtitle, MAX_PATH, &title_len);

			CloseHandle(hWinamp);

			params["title"]  = Text::acpToUtf8(realtitle);
			if (ss->getBool(Conf::USE_MAGNETS_IN_PLAYERS_SPAM))
			{
				string filepath = Text::acpToUtf8(name);
				params["filepath"] = filepath;
				const string magnet = getMagnetByPath(filepath);
				params["magnet"] = magnet;
			}
		}
#else
		// there's some winamp bug with scrolling. wa5.09x and 5.1 or something.. see:
		// http://forums.winamp.com/showthread.php?s=&postid=1768775#post1768775
		tstring::size_type starpos = title.find(_T("***"));
		if (starpos != tstring::npos && starpos >= 1)
		{
			tstring firstpart = title.substr(0, starpos - 1);
			if (firstpart == title.substr(title.size() - firstpart.size(), title.size()))
			{
				// fix title
				title = title.substr(starpos);
			}
		}
		// fix the title if scrolling is on, so need to put the stairs to the end of it
		tstring titletmp;
		if (title.find(_T("***")) != tstring::npos)
			titletmp = title.substr(title.find(_T("***")) + 2, title.size());
		title = titletmp + title.substr(0, title.size() - titletmp.size());
		if (title.find(_T('.'))  != tstring::npos)
			title = title.substr(title.find(_T('.')) + 2, title.size());
		if (title.rfind(_T('-')) != tstring::npos)
		{
			params["title"] = Text::fromT(title.substr(0, title.rfind(_T('-')) - 1));
		}
#endif
		int curPos = SendMessage(playerWnd, WM_USER, 0, IPC_GETOUTPUTTIME);
		int length = SendMessage(playerWnd, WM_USER, 1, IPC_GETOUTPUTTIME);
		if (curPos == -1)
		{
			curPos = 0;
		}
		else
		{
			curPos /= 1000;
		}
		int intPercent;
		if (length > 0)
		{
			intPercent = curPos * 100 / length;
		}
		else
		{
			length = 0;
			intPercent = 0;
		}
		params["percent"] = Util::toString(intPercent) + '%';
		params["elapsed"] = Util::formatSeconds(curPos, true);
		params["length"] = Util::formatSeconds(length, true);
		const int numFront = min(max(intPercent / 10, 0), 10),
		          numBack = min(max(10 - 1 - numFront, 0), 10);
		string inFront = string(numFront, '-'),
		       inBack = string(numBack, '-');
		params["bar"] = '[' + inFront + (state ? '|' : '-') + inBack + ']';
		int waSampleRate = SendMessage(playerWnd, WM_USER, 0, IPC_GETINFO),
		    waBitRate = SendMessage(playerWnd, WM_USER, 1, IPC_GETINFO),
		    waChannels = SendMessage(playerWnd, WM_USER, 2, IPC_GETINFO);
		//[!] SSA fix for QCD
		if (playerType == 1 || ss->getBool(Conf::USE_BITRATE_FIX_FOR_SPAM))
		{
			if (waSampleRate > 100) // if in Herz
				waSampleRate = waSampleRate / 1000.0;
			if (waBitRate > 10000)  // if in Bits
				waBitRate = waBitRate / 1000.0;
		}
		//[!] SSA fix for AIMP
		params["bitrate"] = Util::toString(waBitRate) + "kbps";
		params["sample"] = Util::toString(waSampleRate) + "kHz";
		// later it should get some improvement:
		string waChannelName;
		switch (waChannels)
		{
			case 2:
				waChannelName = "stereo";
				break;
			case 6:
				waChannelName = "5.1 surround";
				break;
			default:
				waChannelName = "mono";
		}
		params["channels"] = waChannelName;
		//params["channels"] = (waChannels==2?"stereo":"mono"); // 3+ channels? 0 channels?
		return formatParams(playerType != 1 ? Conf::WINAMP_FORMAT : Conf::QCDQMP_FORMAT, params);
	}
	return Util::emptyString;
}

string Players::getJASpam(JAControl* jaControl)
{
	if (!jaControl || !jaControl->isJARunning())
		return Util::emptyString;
	StringMap params;
	jaControl->JAUpdateAllInfo();
	params["filepath"] = Text::acpToUtf8(jaControl->getJATrackFileName());
	params["title"] = Text::acpToUtf8(jaControl->getJATrackTitle());
	params["artist"] = Text::acpToUtf8(jaControl->getJATrackArtist());
	if (jaControl->isJAPaused())
		params["state"] = "paused";
	else if (jaControl->isJAPlaying())
		params["state"] = "playing";
	else if (jaControl->isJAStopped())
		params["state"] = "stopped";

	params["elapsed"] = Text::acpToUtf8(jaControl->getJACurrTimeString());
	int intPercent  = jaControl->getJATrackProgress() * 100;
	params["percent"] = Util::toString(intPercent) + '%';

	int numFront = min(max(intPercent / 10, 0), 10),
	    numBack = min(max(10 - 1 - numFront, 0), 10);
	string inFront = string(numFront, '-'),
	       inBack = string(numBack, '-');
	params["bar"] = Text::acpToUtf8('[' + inFront + (jaControl->isJAPlaying() ? '|' : '-') + inBack + ']');

	params["length"] = Text::acpToUtf8(jaControl->getJACurrTimeString(false));
	params["version"] = Text::acpToUtf8(jaControl->getJAVersion());
	const auto* ss = SettingsManager::instance.getUiSettings();
	if (ss->getBool(Conf::USE_MAGNETS_IN_PLAYERS_SPAM))
	{
		string magnet = getMagnetByPath(params["filepath"]);
		params["magnet"] = magnet;
	}
	return formatParams(Conf::JETAUDIO_FORMAT, params);
}
