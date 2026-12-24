/*****************************************************************************\
* Copyright (c), Future Entertainment World / Seoul, Republic of Korea        *
* All Rights Reserved.                                                        *
*                                                                             *
* This document contains proprietary and confidential information.  No        *
* parts of this document or the computer program it embodies may be in        *
* any way copied, duplicated, reproduced, translated into a different         *
* programming language, or distributed to any person, company, or             *
* corporation without the prior written consent of Future Entertainment World *
\*****************************************************************************/

#include "stdafx.h"
#include "dragon.h"
#include "directinput.h"
#include "WideStartUi.h"
#include "Stdio.h"


#include "Tool.h"








///////////////////////////////////////////////////////////////////////////////
// Global variables

IDirectInput8*			g_lpDirectInput = NULL;
IDirectInputDevice8*		g_lpKeyboard = NULL;

BYTE					g_aCurrentKeys[ 256 ];
BYTE					g_aPrevKeys[ 256 ];

///////////////////////////////////////////////////////////////////////////////
// Function prototypes

HRESULT		InitDirectInput( HWND hWnd, HINSTANCE hInstance, BOOL bActive );
HRESULT		SetAcquire( BOOL bFlag );
HRESULT		UpdateInputState( void );
HRESULT		CleanupDirectInput( void );



///////////////////////////////////////////////////////////////////////////////
// Functions

HRESULT
InitDirectInput( HWND hWnd, HINSTANCE hInstance, BOOL bActive )
{	
	HRESULT	hResult;
	
	hResult = DirectInput8Create( hInstance, DIRECTINPUT_VERSION,
		IID_IDirectInput8, (LPVOID*)&g_lpDirectInput, NULL );
	if ( hResult != DI_OK )
	{
		return	hResult;
	}
	
//	keyboard
//	rval = lpDID->QueryInterface(IID_IDirectInputDevice2, (LPVOID*)&m_Device);

	hResult = g_lpDirectInput->CreateDevice( GUID_SysKeyboard, &g_lpKeyboard, NULL );
	if ( hResult != DI_OK )
	{
		return	hResult;
	}
	
	hResult = g_lpKeyboard->SetDataFormat( &c_dfDIKeyboard );
	if ( hResult != DI_OK )
	{
		return	hResult;
	}
	
	hResult = g_lpKeyboard->SetCooperativeLevel( hWnd, DISCL_NONEXCLUSIVE | DISCL_FOREGROUND );
	if ( hResult != DI_OK )
	{
		return	hResult;
	}
	
	
	SetAcquire( bActive );
	
	return	DI_OK;
}	
	
HRESULT
SetAcquire( BOOL bFlag )
{	
	HRESULT	hr = DI_OK;
	if ( g_lpKeyboard == NULL )
	{
		return	S_FALSE;
	}
	
	if ( bFlag )
	{
		hr = g_lpKeyboard->Acquire( );
	} 
	else 
	{
		g_lpKeyboard->Unacquire( );
	}
	
	// Diagnostic only: record activation-time acquisition failures.  A failed
	// Acquire() here used to be ignored, leaving the keyboard unacquired while
	// g_bIsActive was already TRUE (see UpdateInputState below).
	{
		char dbg[160];
		sprintf(dbg, "active=%d fg=%d focus=%d hr=0x%08lX", (int)bFlag,
			(g_hwndMain && GetForegroundWindow()==g_hwndMain) ? 1 : 0,
			(g_hwndMain && GetFocus()==g_hwndMain) ? 1 : 0,
			(unsigned long)hr);
		WideTrace("INPUT_ACQ", dbg);
	}
	return	DI_OK;
}	
	
HRESULT
UpdateInputState( void )
{		
	// keyboard
	if ( g_lpKeyboard == NULL )
	{
		return	DI_OK;
	}

	HRESULT	hResult = g_lpKeyboard->GetDeviceState( sizeof( g_aCurrentKeys ), g_aCurrentKeys );
	if ( hResult == DI_OK )
	{
		return	DI_OK;
	}

	// The device can stay unacquired even while the window is active: SetAcquire()
	// during WM_ACTIVATE ignores a failed Acquire() (the window may not be foreground
	// yet at that instant).  The old loop only retried DIERR_INPUTLOST, so
	// DIERR_NOTACQUIRED persisted forever: GameProc skipped MouseProc() every frame,
	// the camera and Mapx/Mapy froze (0 on first entry), IsScreenArea() culled the
	// hero and every NPC, and nothing recovered until the next window activation.
	// Retry Acquire once whenever the read fails.  If we are really not foreground,
	// Acquire() fails harmlessly and we return the error as before; no busy loop.
	hResult = g_lpKeyboard->Acquire( );
	if ( hResult != DI_OK )
	{
		return	hResult;
	}
	return	g_lpKeyboard->GetDeviceState( sizeof( g_aCurrentKeys ), g_aCurrentKeys );
}		
		
HRESULT	
CleanupDirectInput( void )
{		
	if ( g_lpKeyboard != NULL )
	{	
		g_lpKeyboard->Unacquire( );
		g_lpKeyboard->Release( );
		g_lpKeyboard = NULL;
	}	
		
	if ( g_lpDirectInput != NULL )
	{	
		g_lpDirectInput->Release( );
		g_lpDirectInput = NULL;
	}	
			
	return	DI_OK;
}		
		

















