/*
*
*    This program is free software; you can redistribute it and/or modify it
*    under the terms of the GNU General Public License as published by the
*    Free Software Foundation; either version 2 of the License, or (at
*    your option) any later version.
*
*    This program is distributed in the hope that it will be useful, but
*    WITHOUT ANY WARRANTY; without even the implied warranty of
*    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
*    General Public License for more details.
*
*    You should have received a copy of the GNU General Public License
*    along with this program; if not, write to the Free Software Foundation,
*    Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
*
*    In addition, as a special exception, the author gives permission to
*    link the code of this program with the Half-Life Game Engine ("HL
*    Engine") and Modified Game Libraries ("MODs") developed by Valve,
*    L.L.C ("Valve").  You must obey the GNU General Public License in all
*    respects for all of the code used other than the HL Engine and MODs
*    from Valve.  If you modify this file, you may extend this exception
*    to your version of the file, but you are not obligated to do so.  If
*    you do not wish to do so, delete this exception statement from your
*    version.
*
*/

#include "precompiled.h"

texlumpinfo_t* lumpinfo;
int nTexLumps;
FILE* texfiles[128];
int nTexFiles;

// The lump TEX_LoadLump last read, grown to the largest the map uses and freed with the WAD list.
// It used to be a 348,996-byte array on Mod_LoadTextures' stack, which holds a 512x512 texture
// at most. Sven Co-op's official map snd uses 1024x1024 ones (snd.wad snd_road2a..d, 1,393,452
// bytes): the read ran off the top of the stack over the environment, failed there, and the
// Sys_Error that followed died in getenv -- a segfault on every changelevel to snd.
static unsigned char *g_texLump;
static int g_texLumpSize;

unsigned char texgammatable[256];
texture_t * r_notexture_mip;

int nummiptex;
char miptex[512][64];

cvar_t r_wadtextures = { "r_wadtextures", "0", 0, 0.0f, NULL };

void SafeRead(FileHandle_t f, void *buffer, int count)
{
	if (FS_Read(buffer, count, 1, f) != count)
		Sys_Error("%s: File read failure", __func__);
}

void CleanupName(char *in, char *out)
{
	int i = 0;
	while (in[i] && i < 16) {
		out[i] = toupper(in[i]);
		i++;
	}

	while (i < 16) {
		out[i++] = 0;
	}
}

int lump_sorter(const void *lump1, const void *lump2)
{
	const texlumpinfo_t *plump1 = (const texlumpinfo_t *)lump1;
	const texlumpinfo_t *plump2 = (const texlumpinfo_t *)lump2;
	return Q_strcmp(plump1->lump.name, plump2->lump.name);
}

void ForwardSlashes(char *pname)
{
	while (*pname) {
		if (*pname == '\\')
			*pname = '/';

		pname++;
	}
}

qboolean TEX_InitFromWad(char *path)
{
	char *pszWadFile;
	FileHandle_t texfile;
	char szTmpPath[1024];
	char wadName[260];
	char wadPath[260];
	wadinfo_t header;

	Q_strncpy(szTmpPath, path, 1022);
	szTmpPath[1022] = 0;
	if (!Q_strchr(szTmpPath, ';'))
		Q_strcat(szTmpPath, ";");
	for (pszWadFile = strtok(szTmpPath, ";"); pszWadFile; pszWadFile = strtok(NULL, ";"))
	{
		ForwardSlashes(pszWadFile);
		COM_FileBase(pszWadFile, wadName);
		Q_snprintf(wadPath, 0x100u, "%s", wadName);
		COM_DefaultExtension(wadPath, ".wad");

		if (Q_strstr(wadName, "pldecal") || Q_strstr(wadName, "tempdecal"))
			continue;

#ifdef REHLDS_SVEN
		// Svengine treats a WAD it cannot use as the map's problem, not the server's: it
		// prints and carries on, and the textures it would have held are reported missing
		// one by one by TEX_LoadLump. Official maps depend on that -- sandstone names
		// hezus_dev.wad, which no Sven Co-op install ships, and a Sys_Error here took the
		// server down every time the map cycle reached it. Messages and the skip list are
		// retail engine_i686.so's (the per-WAD loader at 0x7CEF0).
		if (!Q_stricmp(wadName, "gfx") || !Q_stricmp(wadName, "cached") || !Q_stricmp(wadName, "fonts"))
		{
			Con_DPrintf("Skipping WAD File '%s'\n", wadPath);
			continue;
		}

		if (nTexFiles >= (int)ARRAYSIZE(texfiles))
		{
			Con_Printf("Error: Could not load '%s'. Too many WAD files (%d max).\n", wadPath, (int)ARRAYSIZE(texfiles));
			continue;
		}

		texfile = FS_Open(wadPath, "rb");
		if (!texfile)
		{
			Con_Printf("Error: '%s' not found.\n", wadPath);
			continue;
		}
#endif // REHLDS_SVEN

#ifdef REHLDS_FIXES
		if (g_psv.state == ss_loading
		 && Q_stricmp(wadPath, "halflife.wad")
		 && Q_stricmp(wadPath, "xeno.wad")
		 && Q_stricmp(wadPath, "decals.wad"))
			PF_precache_generic_I(wadPath);
#endif // REHLDS_FIXES

#ifndef REHLDS_SVEN
		texfile = FS_Open(wadPath, "rb");
		if (!texfile)
			Sys_Error("%s: couldn't open %s\n", __func__, wadPath);
#endif // !REHLDS_SVEN

		texfiles[nTexFiles++] = texfile;
		Con_DPrintf("Using WAD File: %s\n", wadPath);
		SafeRead(texfile, &header, 12);
		if (Q_strncmp(header.identification, "WAD2", 4) && Q_strncmp(header.identification, "WAD3", 4))
		{
#ifdef REHLDS_SVEN
			Con_Printf("Error: '%s' isn't a valid WAD file.\n", wadPath);
			FS_Close(texfile);
			texfiles[--nTexFiles] = NULL;
			continue;
#else // !REHLDS_SVEN
			Sys_Error("%s: %s isn't a wadfile", __func__, wadPath);
#endif // REHLDS_SVEN
		}

		header.numlumps = LittleLong(header.numlumps);
		header.infotableofs = LittleLong(header.infotableofs);
		FS_Seek(texfile, header.infotableofs, FILESYSTEM_SEEK_HEAD);
		lumpinfo = (texlumpinfo_t *)Mem_Realloc(lumpinfo, sizeof(texlumpinfo_t) * (header.numlumps + nTexLumps));

		for (int i = 0; i < header.numlumps; i++, nTexLumps++)
		{
			SafeRead(texfile, &lumpinfo[nTexLumps], sizeof(lumpinfo_t));
			CleanupName(lumpinfo[nTexLumps].lump.name, lumpinfo[nTexLumps].lump.name);
			lumpinfo[nTexLumps].lump.filepos = LittleLong(lumpinfo[nTexLumps].lump.filepos);
			lumpinfo[nTexLumps].lump.disksize = LittleLong(lumpinfo[nTexLumps].lump.disksize);
			lumpinfo[nTexLumps].iTexFile = nTexFiles - 1;
		}

	}
	qsort(lumpinfo, nTexLumps, sizeof(texlumpinfo_t), lump_sorter);
	return 1;
}

void TEX_CleanupWadInfo(void)
{
	if (lumpinfo)
	{
		Mem_Free(lumpinfo);
		lumpinfo = 0;
	}

	for (int i = 0; i < nTexFiles; i++)
	{
		if (texfiles[i])
			FS_Close(texfiles[i]);
		texfiles[i] = NULL;
	}

	nTexLumps = 0;
	nTexFiles = 0;

	if (g_texLump)
	{
		Mem_Free(g_texLump);
		g_texLump = NULL;
		g_texLumpSize = 0;
	}
}

// The lump's bytes, valid until the next call or TEX_CleanupWadInfo; NULL when no WAD has it.
unsigned char *TEX_LoadLump(char *name, int *size)
{
	texlumpinfo_t *found;
	texlumpinfo_t key;

	*size = 0;
	CleanupName(name, key.lump.name);
	found = (texlumpinfo_t *)bsearch(&key, lumpinfo, nTexLumps, sizeof(texlumpinfo_t), lump_sorter);
	if (!found)
	{
		Con_SafePrintf("WARNING: texture lump \"%s\" not found\n", name);
		return NULL;
	}

	const int disksize = found->lump.disksize;
	if (disksize < (int)sizeof(miptex_t) || disksize > MAX_TEXTURE_LUMP)
	{
		Con_SafePrintf("WARNING: texture lump \"%s\" has an impossible size (%d bytes)\n", name, disksize);
		return NULL;
	}

	if (disksize > g_texLumpSize)
	{
		g_texLump = (unsigned char *)Mem_Realloc(g_texLump, disksize);
		g_texLumpSize = disksize;
	}

	FS_Seek(texfiles[found->iTexFile], found->lump.filepos, FILESYSTEM_SEEK_HEAD);
	if (FS_Read(g_texLump, disksize, 1, texfiles[found->iTexFile]) != disksize)
	{
		// A WAD cut short: the texture is missing, as it would be in a WAD that lacks it.
		Con_SafePrintf("WARNING: texture lump \"%s\" could not be read (%d bytes)\n", name, disksize);
		return NULL;
	}

	*size = disksize;
	return g_texLump;
}

// The bytes a texture with this header needs -- header, 4 mip levels, palette size, palette --
// when `size` bytes hold all of it and the dimensions are ones the engine can store; else 0.
// The header and the palette size come from the file, so both are checked before they are used.
// Takes the header with width and height already in host order, as Mod_LoadTextures has it.
int TEX_MiptexLumpBytes(const miptex_t *mt, int size)
{
	if (size < (int)sizeof(miptex_t) + 2)
		return 0;

	const unsigned width = mt->width;
	const unsigned height = mt->height;
	if (!width || !height || width > MAX_TEXTURE_SIDE || height > MAX_TEXTURE_SIDE)
		return 0;

	const int pixels = 85 * (int)width * (int)height / 64;
	const int withPaletteSize = (int)sizeof(miptex_t) + pixels + 2;
	if (withPaletteSize > size)
		return 0;

	const int palette = *(const uint16 *)((const unsigned char *)mt + sizeof(miptex_t) + pixels);
	const int total = withPaletteSize + palette * 3;
	if (total > size)
		return 0;

	return total;
}

int FindMiptex(char *name)
{
	int i = 0;
	for (i = 0; i < nummiptex; i++)
	{
		if (!Q_stricmp(name, miptex[i]))
			return i;
	}

	if (nummiptex == 512)
		Sys_Error("%s: Exceeded MAX_MAP_TEXTURES", __func__);

	Q_strncpy(miptex[i], name, 63);
	miptex[i][63] = 0;
	++nummiptex;
	return i;
}

void TEX_AddAnimatingTextures(void)
{
	char name[32];

	int base = nummiptex;
	for (int i = 0; i < base; i++)
	{
		if (miptex[i][0] != '+' && miptex[i][0] != '-')
			continue;

		Q_strncpy(name, miptex[i], sizeof(name) - 1);
		name[sizeof(name) - 1] = 0;

		for (int j = 0; j < 20; j++)
		{
			if (j >= 10)
				name[1] = j + 55;
			else
				name[1] = j + 48;

			for (int k = 0; k < nTexLumps; k++)
			{
				if (!Q_strcmp(name, lumpinfo[k].lump.name))
				{
					FindMiptex(name);
					break;
				}
			}
		}
	}

	if (nummiptex != base)
		Con_DPrintf("added %i texture frames\n", nummiptex - base);
}
