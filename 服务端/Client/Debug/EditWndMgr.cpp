// EditWndMgr.cpp: implementation of the CEditWndMgr class.
//
//////////////////////////////////////////////////////////////////////

#include "stdafx.h"
#include "Chat.h"
#include "Hangul.h"
#include "menu.h"
#include "dragon.h"
#include "Hong_Sub.h"
#include "Map.h"
#include "CharDataTable.h"
#include "TeamBattle.h"
#include "GameProc.h"
#include "LineCommand.h"
#include "Tool.h"
#include "Hong_Sprite.h"
#include "directsound.h"
#include "SmallMenu.h"
#include "resource.h"
#include "MenuSet.h"
#include "SmallMenuSet.h"
#include "smallmenu.h"
#include "EditWndMgr.h"
#ifdef GM_DEV_BUILD
#include "GmDevPanel.h"
#include "GmDevMap.h"
#include "GmDevMerc.h"
#include "GmDevTeleport.h"
#endif

bool g_ControlKeyOn;

#ifdef GM_DEV_BUILD
// M2.1-fix: while chat (or another edit child) owns keyboard focus, real F9/Esc
// WM_KEYDOWN messages go to the child edit WndProc, not the main window.  Route
// them through the GM panel hotkey handler first (Esc hides a visible panel).
static bool GmDevPanelHandleEditKey(UINT msg, WPARAM wParam, LPARAM lParam)
{
    if (msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN)
    {
        if (GmDevTeleportOnKeyDown(wParam, lParam)) return true;
        if (GmDevMapOnKeyDown(wParam, lParam)) return true;
        // task-118 (D2): the chat EDIT keeps Win32 focus after /merc ui; route Esc here
        // too so ONE Esc closes the mercenary panel (map editor still closes first).
        if (GmDevMercOnKeyDown(wParam, lParam)) return true;
        return GmDevPanelOnKeyDown(wParam, lParam);
    }
    return false;
}
#endif

extern void DoButtonCheckOfMenu( int i, int j );
extern void DoQuickmemoryByKeyInput(const int iInputKey,bool bIsDikCheck);

#ifdef STRICT
	WNDPROC	g_ParentProcAddress = NULL;
#else
	FARPROC	g_ParentProcAddress = NULL;
#endif

//////////////////////////////////////////////////////////////////////
// Construction/Destruction
//////////////////////////////////////////////////////////////////////
CEditWndMgr EWndMgr;
CEditWndMgr::CEditWndMgr()
{
	Clear();
}

CEditWndMgr::~CEditWndMgr()
{
	Clear();
}

HWND SetFocus2( const int iIndex)//021001 lsw
{
	return EWndMgr.SetWndFocus(iIndex);
}

HWND CEditWndMgr::SetWndFocus(int iIndex)
{
	HWND hWnd = 0;
#ifdef STRICT
	WNDPROC	ProcAddress;
#else
	FARPROC	ProcAddress;
#endif
	for(wndItor itor = vtWnd.begin() ;itor != vtWnd.end();itor++)//인덱스와 일치하는 윈도우를 받는다
	{
		if(iIndex == (*itor).iIndex)
		{
			hWnd		= (*itor).hWnd;
			ProcAddress = (*itor).ProcAddress; 
			break;
		}
	}
	
	for(wndItor itor2 = vtWnd.begin() ;itor2 != vtWnd.end();itor2++)//NowFocus에 물려 준다
	{
		if(HWND_NOW_FOCUS == (*itor2).iIndex)
		{
			(*itor2).hWnd = hWnd;
			(*itor).ProcAddress = ProcAddress;
		}
	}
	return SetFocus( hWnd );
}

int CEditWndMgr::CheckSysKey( UINT uiMessage, WPARAM wParam )
{
	if(WM_SYSKEYDOWN == uiMessage)
	{
		switch( wParam )
		{
		case VK_F4 :
			{
				CallMenu( MN_SYSTEM_LOGOUT, 193, 75, true ); 
				return 0;
			}break;
		}
	}
	return 1;
}

int CEditWndMgr::InitEditWnd()
{
	t_HWndInfo HwndInfo;

	HwndInfo.iIndex = HWND_NOW_FOCUS;
	HwndInfo.hWnd = NULL;
	vtWnd.push_back(HwndInfo);

	HwndInfo.iIndex = HWND_CHAT_INPUT;
	HwndInfo.hWnd = ::CreateWindow( "edit", NULL, WS_CHILD , 1,1, 500, 20, g_hwndMain, NULL, g_hInstance, NULL );
	if(!HwndInfo.hWnd){JustMsg("Edit Window Create Failed(1)"); return 0;}
#ifdef STRICT
	HwndInfo.ProcAddress = ( WNDPROC )::SetWindowLong( HwndInfo.hWnd, GWL_WNDPROC, ( LONG )ChatWndProc );
#else
	HwndInfo.ProcAddress = ( FARPROC )::SetWindowLong( HwndInfo.hWnd, GWL_WNDPROC, ( LONG )ChatWndProc );
#endif
	vtWnd.push_back(HwndInfo);

	HwndInfo.iIndex = HWND_CHAT_TARGET_INPUT;
	HwndInfo.hWnd = ::CreateWindow( "edit", NULL, WS_CHILD, 1,1, 150, 20, g_hwndMain, NULL, g_hInstance, NULL );
	if(!HwndInfo.hWnd){JustMsg("Edit Window Create Failed(1)"); return 0;}
#ifdef STRICT
	HwndInfo.ProcAddress = ( WNDPROC )::SetWindowLong( HwndInfo.hWnd, GWL_WNDPROC, ( LONG )ChatTargetWndProc );
#else
	HwndInfo.ProcAddress = ( FARPROC )::SetWindowLong( HwndInfo.hWnd, GWL_WNDPROC, ( LONG )ChatTargetWndProc );
#endif
	vtWnd.push_back(HwndInfo);

	HwndInfo.iIndex = HWND_1;
	HwndInfo.hWnd = ::CreateWindow( "edit", NULL, WS_CHILD| ES_AUTOHSCROLL , 1,1, 270, 20, g_hwndMain, NULL, g_hInstance, NULL );
	if(!HwndInfo.hWnd){JustMsg("Edit Window Create Failed(1)"); return 0;}
#ifdef STRICT
	HwndInfo.ProcAddress = ( WNDPROC )::SetWindowLong( HwndInfo.hWnd, GWL_WNDPROC, ( LONG )CommonEditWndProc );
#else
	HwndInfo.ProcAddress = ( FARPROC )::SetWindowLong( HwndInfo.hWnd, GWL_WNDPROC, ( LONG )CommonEditWndProc );
#endif
	vtWnd.push_back(HwndInfo);

	HwndInfo.iIndex = HWND_2;
	HwndInfo.hWnd = ::CreateWindow( "edit", NULL, WS_CHILD| ES_AUTOHSCROLL , 1,1, 270, 20, g_hwndMain, NULL, g_hInstance, NULL );
	if(!HwndInfo.hWnd){JustMsg("Edit Window Create Failed(1)"); return 0;}
#ifdef STRICT
	HwndInfo.ProcAddress = ( WNDPROC )::SetWindowLong( HwndInfo.hWnd, GWL_WNDPROC, ( LONG )CommonEditWndProc );
#else
	HwndInfo.ProcAddress = ( FARPROC )::SetWindowLong( HwndInfo.hWnd, GWL_WNDPROC, ( LONG )CommonEditWndProc );
#endif
	vtWnd.push_back(HwndInfo);

	HwndInfo.iIndex = HWND_3;
	HwndInfo.hWnd = ::CreateWindow( "edit", NULL, WS_CHILD| ES_AUTOHSCROLL |ES_WANTRETURN|ES_AUTOVSCROLL|ES_MULTILINE, 1,1, 265, 20, g_hwndMain, NULL, g_hInstance, NULL );
	if(!HwndInfo.hWnd){JustMsg("Edit Window Create Failed(1)"); return 0;}
#ifdef STRICT
	HwndInfo.ProcAddress = ( WNDPROC )::SetWindowLong( HwndInfo.hWnd, GWL_WNDPROC, ( LONG )CommonEditWndProc );
#else
	HwndInfo.ProcAddress = ( FARPROC )::SetWindowLong( HwndInfo.hWnd, GWL_WNDPROC, ( LONG )CommonEditWndProc );
#endif
	vtWnd.push_back(HwndInfo);

	HwndInfo.iIndex = HWND_BBS;
	HwndInfo.hWnd = ::CreateWindow( "edit", NULL, WS_CHILD| ES_AUTOHSCROLL , 1,1, 265, 20, g_hwndMain, NULL, g_hInstance, NULL );
	if(!HwndInfo.hWnd){JustMsg("Edit Window Create Failed(1)"); return 0;}
#ifdef STRICT
	HwndInfo.ProcAddress = ( WNDPROC )::SetWindowLong( HwndInfo.hWnd, GWL_WNDPROC, ( LONG )CommonEditWndProc );
#else
	HwndInfo.ProcAddress = ( FARPROC )::SetWindowLong( HwndInfo.hWnd, GWL_WNDPROC, ( LONG )CommonEditWndProc );
#endif
	vtWnd.push_back(HwndInfo);

	HwndInfo.iIndex = HWND_MAIL1;
	HwndInfo.hWnd = ::CreateWindow( "edit", NULL, WS_CHILD| ES_AUTOHSCROLL , 1,1, 265, 20, g_hwndMain, NULL, g_hInstance, NULL );
	if(!HwndInfo.hWnd){JustMsg("Edit Window Create Failed(1)"); return 0;}
#ifdef STRICT
	HwndInfo.ProcAddress = ( WNDPROC )::SetWindowLong( HwndInfo.hWnd, GWL_WNDPROC, ( LONG )MailWndProc1 );
#else
	HwndInfo.ProcAddress = ( FARPROC )::SetWindowLong( HwndInfo.hWnd, GWL_WNDPROC, ( LONG )MailWndProc1 );
#endif
	vtWnd.push_back(HwndInfo);

	HwndInfo.iIndex = HWND_MAIL2;
	HwndInfo.hWnd = ::CreateWindow( "edit", NULL, WS_CHILD| ES_AUTOHSCROLL , 1,1, 265, 20, g_hwndMain, NULL, g_hInstance, NULL );
	if(!HwndInfo.hWnd){JustMsg("Edit Window Create Failed(1)"); return 0;}
#ifdef STRICT
	HwndInfo.ProcAddress = ( WNDPROC )::SetWindowLong( HwndInfo.hWnd, GWL_WNDPROC, ( LONG )MailWndProc2 );
#else
	HwndInfo.ProcAddress = ( FARPROC )::SetWindowLong( HwndInfo.hWnd, GWL_WNDPROC, ( LONG )MailWndProc2 );
#endif
	vtWnd.push_back(HwndInfo);

	HwndInfo.iIndex = HWND_MAIL3;
	HwndInfo.hWnd = ::CreateWindow( "edit", NULL, WS_CHILD| ES_AUTOHSCROLL |ES_AUTOVSCROLL| ES_WANTRETURN | ES_MULTILINE, 1,1, 265, 20, g_hwndMain, NULL, g_hInstance, NULL );
	if(!HwndInfo.hWnd){JustMsg("Edit Window Create Failed(1)"); return 0;}
#ifdef STRICT
	HwndInfo.ProcAddress = ( WNDPROC )::SetWindowLong( HwndInfo.hWnd, GWL_WNDPROC, ( LONG )MailWndProc3 );
#else
	HwndInfo.ProcAddress = ( FARPROC )::SetWindowLong( HwndInfo.hWnd, GWL_WNDPROC, ( LONG )MailWndProc3 );
#endif
	vtWnd.push_back(HwndInfo);

	g_ParentProcAddress = HwndInfo.ProcAddress;
	
	HwndInfo.iIndex = HWND_GAME_MAIN;//게임윈도우 등록
	HwndInfo.hWnd  = g_hwndMain;
	vtWnd.push_back(HwndInfo);
	return 1;
}

void CEditWndMgr::DestroyEditWnd()
{
	for(wndItor itor = vtWnd.begin() ;itor != vtWnd.end();itor++)
	{
		if(HWND_NOW_FOCUS != (*itor).iIndex)
		{
			if((*itor).hWnd)
			{
				DestroyWindow((*itor).hWnd);
				(*itor).hWnd = NULL;
			}
		}
	}
}

void CEditWndMgr::ClearAllTxt()//입력된 내용을 모두 지웁니다.//""를 넣는겁니다.
{
	for(int i = HWND_NOW_FOCUS;  HWND_GAME_MAIN >i;i++)
	{
		ClearTxt(i);
	}
}

void CEditWndMgr::ClearTxt(const int iIndex)//선택한 에디트 박스의 내용을 지웁니다.
{	
	for(wndItor itor = vtWnd.begin() ;itor != vtWnd.end();itor++)
	{
		if(iIndex == (*itor).iIndex )
		{
			SetTxt(iIndex,"");
		}
	}
}

void CEditWndMgr::Clear()
{
	DestroyEditWnd();
	vtWnd.clear();
}

//에디트 박스에 연결될 프로시져
LRESULT CALLBACK CommonEditWndProc( HWND hWnd, UINT uiMessage, WPARAM wParam, LPARAM lParam )
{
	if (uiMessage == WM_SETCURSOR) { ::SetCursor(NULL); return TRUE; } // FOCUS-FIX: hide OS I-beam/arrow over hidden EDITs
#ifdef GM_DEV_BUILD
	if (GmDevPanelHandleEditKey(uiMessage, wParam, lParam)) return 0;
#endif
	if( EWndMgr.CheckSysKey( uiMessage, wParam ) == 0 ) return 0;

	switch ( uiMessage )
	{
	case WM_INPUTLANGCHANGE :	
		{
			::CheckChineseInput( hWnd, lParam );
		}break;

	case	WM_KEYDOWN:
		{
			int		nVirtKey = ( int )wParam;	// virtual-key code 
			LPARAM	lKeyData = lParam;			// key data
			switch ( nVirtKey )
			{
				case	VK_LEFT:
				case	VK_RIGHT:
				case	VK_UP:
				case	VK_DOWN:
				case	VK_HOME:
				case	VK_INSERT:
				case	VK_DELETE:
				{
					return	0;
				}break;
			}
		}break;
	case WM_KEYUP:
		{
			int		nVirtKey = ( int )wParam;	// virtual-key code 
			LPARAM	lKeyData = lParam;			// key data
			switch ( nVirtKey )
			{
			case	VK_RETURN:
			case	VK_TAB:		
				{
					if(SMenu[MN_GUILD_REGIST_DEGREE].bActive) 
					{
						SMenu[MN_GUILD_REGIST_DEGREE].work++;
						SMenu[MN_GUILD_REGIST_DEGREE].work %= 5;
						SetWindowText( hWnd, "" );
					}
					if(SMenu[MN_LOGIN].bActive)//메인 인터페이스 입력 전이라면
					{
						switch(EWndMgr.GetFocusWndIndex())
						{
						case HWND_1:
							{
								id_password = false;
								EWndMgr.SetWndFocus(HWND_2);
							}break;
						case HWND_2:
							{
								switch (nVirtKey)
								{
								case	VK_RETURN:
									{
										SMenu[MN_LOGIN].nField[0].fCheakFlag=TRUE;
										EWndMgr.SetWndFocus(HWND_GAME_MAIN);
									}break;
								case	VK_TAB:	
									{
										id_password = true;
										EWndMgr.SetWndFocus(HWND_1);
									}break;
								}
							}break;
						default:
							{
							}break;
						}
					}
					g_aCurrentKeys[DIK_RETURN] = 0;
				}break;	
			}
		}break;
	case WM_CHAR: 
		{
			int		nVirtKey = ( int )wParam;	// virtual-key code 
			LPARAM	lKeyData = lParam;			// key data

			switch ( nVirtKey )//엔터나 탭 치면 삑삑 소리나는거 방지
			{
				case	VK_RETURN: return 0;
				case	VK_TAB: return 0;
			}
		}break;
	}
	return	CallWindowProc( g_ParentProcAddress, hWnd, uiMessage, wParam, lParam );
}

LRESULT CALLBACK ChatWndProc( HWND hWnd, UINT uiMessage, WPARAM wParam, LPARAM lParam )
{
	if (uiMessage == WM_SETCURSOR) { ::SetCursor(NULL); return TRUE; } // FOCUS-FIX: hide OS I-beam/arrow over hidden EDITs
#ifdef GM_DEV_BUILD
	if (GmDevPanelHandleEditKey(uiMessage, wParam, lParam)) return 0;
#endif
	if( EWndMgr.CheckSysKey( uiMessage, wParam ) == 0 ) return 0;

	switch ( uiMessage )
	{
	case WM_INPUTLANGCHANGE :	
		{
			::CheckChineseInput( hWnd, lParam );
		}break;
	case WM_KEYDOWN:
		{
			const int	nVirtKey = ( int )wParam;	// virtual-key code 
			LPARAM	lKeyData = lParam;			// key data
			switch ( nVirtKey )
			{
			case	VK_UP:
			case	VK_DOWN:
			case	VK_LEFT:
			case	VK_RIGHT:
			case	VK_HOME:
			case	VK_END:
			case	VK_INSERT:
			case	VK_DELETE:
				{
					return	0;
				}break;
			case	VK_TAB:	
				{
					const int iTarget = GetChatTarget();
					switch(iTarget)
					{
						case CHAT_TARGET_WISPER1	:
						case CHAT_TARGET_WISPER2	:
						case CHAT_TARGET_WISPER3	:
						case CHAT_TARGET_WISPER4	:
						case CHAT_TARGET_WISPER5	:
							{
								char temp[MAX_CHAT_STRING_]={""};
								EWndMgr.ClearTxt(HWND_CHAT_INPUT);
								SetChatTarget(iTarget+1);
							}break;
						case CHAT_TARGET_GUILD:
							{
								char temp[MAX_CHAT_STRING_]={""};
								EWndMgr.ClearTxt(HWND_CHAT_INPUT);
								SetChatTarget(SELECT_WISPER_MODE);
							}break;
						case CHAT_TARGET_NORMAL:
							{
								char temp[MAX_CHAT_STRING_]={""};
								EWndMgr.ClearTxt(HWND_CHAT_INPUT);
								SetChatTarget(CHAT_TARGET_GUILD);
							}break;
					}
					return 0;
				}break;
			case	VK_RETURN: 
				{
					bool IsChatModeChange = true;
					switch(GetChatTarget())
					{
					case SELECT_WISPER_MODE	:
					case CHAT_TARGET_WISPER1	:
					case CHAT_TARGET_WISPER2	:
					case CHAT_TARGET_WISPER3	:
					case CHAT_TARGET_WISPER4	:
					case CHAT_TARGET_WISPER5	:
						{
							char temp[MAX_CHAT_STRING_]={""};
							char name[MAX_CHAT_STRING_]={""};
							EWndMgr.GetTxt( HWND_CHAT_INPUT, temp, MAX_CHAT_STRING_-1 );
							EWndMgr.GetTxt( HWND_CHAT_TARGET_INPUT, name, MAX_CHAT_STRING_-1 );
							if( !name[0] )//이름이 없다면
							{
								SetFocus2(HWND_CHAT_TARGET_INPUT);//021001 lsw
							}
							else
							{
								IsChatModeChange = SendChatWisper(name,temp);
								const int iNextFocus = InsertWisperList(name);
								if(!IsChatBoxLock())
								{
									SetChatTarget( CHAT_TARGET_NORMAL );//020530 lsw
								}
								else
								{
									SetChatTarget(iNextFocus);
								}
								EWndMgr.ClearTxt(HWND_CHAT_INPUT);
							}
						}break;
					case CHAT_TARGET_GUILD:
						{
							char temp[MAX_CHAT_STRING_]={""};
							EWndMgr.GetTxt( HWND_CHAT_INPUT, temp, MAX_CHAT_STRING_-1 );
							IsChatModeChange = SendChatGuild( temp );
							EWndMgr.ClearTxt(HWND_CHAT_INPUT);
						}break;
					case CHAT_TARGET_NORMAL:
					default:
						{
							char temp[MAX_CHAT_STRING_]={""};
							EWndMgr.GetTxt( HWND_CHAT_INPUT, temp, MAX_CHAT_STRING_-1 );
							IsChatModeChange = SendChatNormal(temp);
							EWndMgr.ClearTxt(HWND_CHAT_INPUT);
						}break;
					}
					if(IsChatModeChange&&(!IsChatBoxLock()))//채팅모드 닫기 인가?
					{
						SetChatMode(CM_COMMAND,true);
					}
					else
					{
						SetChatMode(CM_MESSAGE);
					}
					return 0;
				}break;//case	VK_RETURN: 
			default:{}break;
			}
		}break;
	case WM_KEYUP:
		{
			const int	nVirtKey = ( int )wParam;	// virtual-key code 
			LPARAM	lKeyData = lParam;			// key data
			switch ( nVirtKey )
			{
			case	VK_UP:
			case	VK_DOWN:
			case	VK_LEFT:
			case	VK_RIGHT:
			case	VK_HOME:
			case	VK_END:
			case	VK_INSERT:
			case	VK_DELETE:
				{
					return	0;
				}
			case	VK_ESCAPE:  
				{
					SetChatTarget(CHATTYPE_NORMAL);//020705 lsw
					SetChatMode(CM_COMMAND,true);
					return 0;
				}break;
			case VK_F1:
			case VK_F2:
			case VK_F3:
			case VK_F4:
			case VK_F5:
			case VK_F6:
			case VK_F7:
			case VK_F8:
				{
					DoQuickmemoryByKeyInput(nVirtKey,false);
					return 0;
				}break;
			}//switch ( nVirtKey )
		}break;
	case WM_CHAR: 
		{
			int		nVirtKey = ( int )wParam;	// virtual-key code 
			LPARAM	lKeyData = lParam;			// key data

			switch ( nVirtKey )
			{
				case	VK_RETURN: return 0;
				case	VK_TAB: return 0;
			}
		}break;
	}
	return	CallWindowProc( g_ParentProcAddress, hWnd, uiMessage, wParam, lParam );
}

LRESULT CALLBACK ChatTargetWndProc( HWND hWnd, UINT uiMessage, WPARAM wParam, LPARAM lParam )
{
	if (uiMessage == WM_SETCURSOR) { ::SetCursor(NULL); return TRUE; } // FOCUS-FIX: hide OS I-beam/arrow over hidden EDITs
#ifdef GM_DEV_BUILD
	if (GmDevPanelHandleEditKey(uiMessage, wParam, lParam)) return 0;
#endif
	if( EWndMgr.CheckSysKey( uiMessage, wParam ) == 0 ) return 0;

	switch ( uiMessage )
	{
	case WM_INPUTLANGCHANGE :
		{
			{::CheckChineseInput( hWnd, lParam );}break;
		}
	case	WM_KEYDOWN:
		{
			int		nVirtKey = ( int )wParam;	// virtual-key code 
			LPARAM	lKeyData = lParam;			// key data

			switch ( nVirtKey )
			{
			case	VK_UP:
			case	VK_DOWN:
			case	VK_LEFT:
			case	VK_RIGHT:
			case	VK_HOME:
			case	VK_END:
			case	VK_INSERT:
			case	VK_DELETE:
				{
					return	0;
				}break;
			case	VK_RETURN:
			case	VK_TAB:			
				{
					int iTarget = GetChatTarget();
					switch(iTarget)
					{
					case SELECT_WISPER_MODE	://귓말 대상 입력 일때 
						{
							char name[MAX_CHAT_STRING_]={""};
							EWndMgr.ClearTxt(HWND_CHAT_INPUT);
							EWndMgr.GetTxt( HWND_CHAT_TARGET_INPUT, name, MAX_CHAT_STRING_-1 );
							if(!name[0])//if No Name
							{
								SetChatTarget(CHAT_TARGET_WISPER1);//goto Next 
							}
							else
							{
								EWndMgr.SetWndFocus(HWND_CHAT_INPUT);
							}
						}break;
					default:
						{
							SetChatMode(CM_MESSAGE);
						}break;
					}
					return 0;
				}break;
			}
		}break;
	case WM_KEYUP: 
		{	
			int		nVirtKey = ( int )wParam;	// virtual-key code 
			LPARAM	lKeyData = lParam;			// key data
			switch ( nVirtKey )
			{
			case	VK_UP:
			case	VK_DOWN:
			case	VK_LEFT:
			case	VK_RIGHT:
			case	VK_HOME:
			case	VK_END:
			case	VK_INSERT:
			case	VK_DELETE:
				{
					return	0;
				}
			case VK_F1:
			case VK_F2:
			case VK_F3:
			case VK_F4:
			case VK_F5:
			case VK_F6:
			case VK_F7:
			case VK_F8:
				{
					DoQuickmemoryByKeyInput(nVirtKey,false);
				}break;
			case	VK_ESCAPE: 
				{
					SetChatTarget(CHATTYPE_NORMAL);//020705 lsw
					SetChatMode(CM_COMMAND,true);
					return 0;
				}break;
			}
		}break;
	case WM_CHAR: 
		{
			int		nVirtKey = ( int )wParam;	// virtual-key code 
			LPARAM	lKeyData = lParam;			// key data

			switch ( nVirtKey )
			{
				case	VK_RETURN: return 0;
				case	VK_TAB: return 0;
			}
		}break;
	}
	return	CallWindowProc( g_ParentProcAddress, hWnd, uiMessage, wParam, lParam );
}

LRESULT CALLBACK MailWndProc1( HWND hWnd, UINT uiMessage, WPARAM wParam, LPARAM lParam )
{
	if (uiMessage == WM_SETCURSOR) { ::SetCursor(NULL); return TRUE; } // FOCUS-FIX: hide OS I-beam/arrow over hidden EDITs
#ifdef GM_DEV_BUILD
	if (GmDevPanelHandleEditKey(uiMessage, wParam, lParam)) return 0;
#endif
	if( EWndMgr.CheckSysKey( uiMessage, wParam ) == 0 ) return 0;

	switch ( uiMessage )
	{
	case WM_INPUTLANGCHANGE :	
		{
			::CheckChineseInput( hWnd, lParam );
		}break;
	case	WM_KEYDOWN:
		{
			int		nVirtKey = ( int )wParam;	// virtual-key code 
			LPARAM	lKeyData = lParam;			// key data

			switch ( nVirtKey )
			{
			case	VK_LEFT:
			case	VK_RIGHT:
			case	VK_UP:
			case	VK_DOWN:
			case	VK_HOME:
			case	VK_INSERT:
			case	VK_DELETE:
				{
					return	0;
				}break;
			case	VK_TAB: 
			case	VK_RETURN: 	
				{
					SMenu[MN_MAIL_WRITE].work=2; 
					SMenu[MN_HUNTER_REGIST].work=2;
					return 0;
				}break;
			}//switch ( nVirtKey )
		}break;
	case WM_CHAR: 
		{
			int		nVirtKey = ( int )wParam;	// virtual-key code 
			LPARAM	lKeyData = lParam;			// key data

			switch ( nVirtKey )
			{
			case	VK_RETURN: {return 0;}break;
			case	VK_TAB: {return 0;}break;
			}//switch ( nVirtKey )
		}break;
	}
	return	CallWindowProc( g_ParentProcAddress, hWnd, uiMessage, wParam, lParam );
}

LRESULT CALLBACK MailWndProc2( HWND hWnd, UINT uiMessage, WPARAM wParam, LPARAM lParam )
{
	if (uiMessage == WM_SETCURSOR) { ::SetCursor(NULL); return TRUE; } // FOCUS-FIX: hide OS I-beam/arrow over hidden EDITs
#ifdef GM_DEV_BUILD
	if (GmDevPanelHandleEditKey(uiMessage, wParam, lParam)) return 0;
#endif
	if( EWndMgr.CheckSysKey( uiMessage, wParam ) == 0 ) return 0;

	switch ( uiMessage )
	{
	case WM_INPUTLANGCHANGE :	
		{
			::CheckChineseInput( hWnd, lParam );
		}break;
	case	WM_KEYDOWN:
		{
			int		nVirtKey = ( int )wParam;	// virtual-key code 
			LPARAM	lKeyData = lParam;			// key data

			switch ( nVirtKey )
			{
		//	case	VK_SHIFT : 
			case	VK_LEFT:
			case	VK_RIGHT:
			case	VK_UP:
			case	VK_DOWN:
			case	VK_HOME:
			case	VK_INSERT:
			case	VK_DELETE:
			{
				return	0;
			}
			case	VK_TAB: 
				{
					if( LeftShiftOn ) 
					{ 
						SMenu[MN_MAIL_WRITE].work=1; 
						SMenu[MN_HUNTER_REGIST].work=1;
						break;
					}
				}//break; 없는겁니다..
			case	VK_RETURN: 	
				{
					SMenu[MN_MAIL_WRITE].work=3; 
					SMenu[MN_HUNTER_REGIST].work=3;
					return 0;
				}break;		
			}//switch ( nVirtKey )
		}break;
	case WM_CHAR: 
		{
			int		nVirtKey = ( int )wParam;	// virtual-key code 
			LPARAM	lKeyData = lParam;			// key data

			switch ( nVirtKey )
			{
				case	VK_RETURN: return 0;
				case	VK_TAB: return 0;
			}
		}break;
	}
	return	CallWindowProc( g_ParentProcAddress, hWnd, uiMessage, wParam, lParam );
}

LRESULT CALLBACK MailWndProc3( HWND hWnd, UINT uiMessage, WPARAM wParam, LPARAM lParam )
{
	if (uiMessage == WM_SETCURSOR) { ::SetCursor(NULL); return TRUE; } // FOCUS-FIX: hide OS I-beam/arrow over hidden EDITs
#ifdef GM_DEV_BUILD
	if (GmDevPanelHandleEditKey(uiMessage, wParam, lParam)) return 0;
#endif
	if( EWndMgr.CheckSysKey( uiMessage, wParam ) == 0 ) return 0;

	switch ( uiMessage )
	{
	case WM_INPUTLANGCHANGE :	
		{
			::CheckChineseInput( hWnd, lParam );
		}break;
	case	WM_KEYDOWN:
		{
			int		nVirtKey = ( int )wParam;	// virtual-key code 
			LPARAM	lKeyData = lParam;			// key data

			switch ( nVirtKey )
			{
		//	case	VK_SHIFT :
			case	VK_LEFT:
			case	VK_UP:
			case	VK_DOWN:
			case	VK_HOME:
			case	VK_INSERT:
			case	VK_DELETE:
			{
				return	0;
			}
			case	VK_TAB: 
				{
					if( LeftShiftOn ) 
					{
						SMenu[MN_MAIL_WRITE].work=2;
						SMenu[MN_HUNTER_REGIST].work=2;
					}
				}//break; 없는것
			case	VK_RETURN: 
				{
					return 0;
				}break;
			}
		}break;
	case WM_CHAR: 
		{
			int		nVirtKey = ( int )wParam;	// virtual-key code 
			LPARAM	lKeyData = lParam;			// key data

			switch ( nVirtKey )
			{
				case	VK_TAB: return 0;
			}
		}break;
	}
	return	CallWindowProc( g_ParentProcAddress, hWnd, uiMessage, wParam, lParam );
}

#ifdef GM_DEV_BUILD
// M1-fix2: GM status/about MessageBoxes deactivate the game and leave keyboard
// focus on the main window.  The login fields are hidden EDIT children
// (HWND_1/HWND_2); while focus is on the main window, typing/Ctrl+V goes to
// the IME/main window and sId/sPassword stay empty.  Redirect main-window
// focus to the active login/name EDIT immediately and repeatedly after a GM
// MessageBox closes (the owner may still be re-enabling or a caller may
// SetForegroundWindow/SetFocus the main window a little later).
static DWORD g_gmdevFocusRedirectUntil = 0;
bool GmDevFocusLoginEditOnMainFocus()
{
    if (!g_hwndMain || !IsWindow(g_hwndMain)) return false;
    // M1-fix3: only redirect during the short window right after a GM dialog/menu
    // close.  Unconditional redirect stole focus from the login "Enter" button
    // during normal direct login (QA R1 regression on ea25748).
    if (!g_gmdevFocusRedirectUntil) return false;
    if ((LONG)(GetTickCount() - g_gmdevFocusRedirectUntil) >= 0) return false;
    if (!IsWindowEnabled(g_hwndMain)) return false;
    const bool loginActive = SMenu[MN_LOGIN].bActive != 0;
    const bool nameActive = SMenu[MN_MAKECHARACTER_NAME].bActive != 0;
    if (!loginActive && !nameActive) return false;
    const int target = loginActive ? (id_password ? HWND_1 : HWND_2) : HWND_3;
    EWndMgr.SetWndFocus(target);
    return GetFocus() == EWndMgr.GetHWnd(target);
}

// Restore activation/DDraw state and the login/name EDIT focus after a GM
// MessageBox or menu exit.  Do not bail out when the window is momentarily
// disabled while MessageBoxA unwinds; the timer below retries.
void GmDevRestoreGameFocus()
{
    if (!g_hwndMain || !IsWindow(g_hwndMain)) return;
    const bool loginActive = SMenu[MN_LOGIN].bActive != 0;
    const bool nameActive = SMenu[MN_MAKECHARACTER_NAME].bActive != 0;
    if (loginActive || nameActive)
    {
        if (IsWindowEnabled(g_hwndMain) && GetForegroundWindow() != g_hwndMain)
        {
            DWORD fgThread = GetWindowThreadProcessId(GetForegroundWindow(), NULL);
            DWORD myThread = GetCurrentThreadId();
            if (fgThread) AttachThreadInput(myThread, fgThread, TRUE);
            ShowWindow(g_hwndMain, SW_SHOW);
            BringWindowToTop(g_hwndMain);
            SetForegroundWindow(g_hwndMain);
            if (fgThread) AttachThreadInput(myThread, fgThread, FALSE);
        }
        if (IsWindowEnabled(g_hwndMain))
        {
            SetActiveWindow(g_hwndMain);
            if (!g_bIsActive) SendMessage(g_hwndMain, WM_ACTIVATE, WA_ACTIVE, 0);
        }
        const int target = loginActive ? (id_password ? HWND_1 : HWND_2) : HWND_3;
        EWndMgr.SetWndFocus(target);
    }
    else if (IsWindowEnabled(g_hwndMain) && GetForegroundWindow() == g_hwndMain && !g_bIsActive)
    {
        SendMessage(g_hwndMain, WM_ACTIVATE, WA_ACTIVE, 0);
    }
}

// ShowInfo can return while the owner window is still being re-enabled, and a
// test harness (or the OS) may SetFocus/SetForegroundWindow the main window just
// after it closes.  Restore immediately, then poll once per 60 ms for ~1.4 s.
static DWORD g_gmdevFocusRestoreUntil = 0;
void GmDevScheduleFocusRestore()
{
    if (!g_hwndMain || !IsWindow(g_hwndMain)) return;
    const DWORD until = GetTickCount() + 1400;
    g_gmdevFocusRestoreUntil = until;
    g_gmdevFocusRedirectUntil = until;
    GmDevRestoreGameFocus();
    SetTimer(g_hwndMain, 0x474D, 60, NULL);
}
void GmDevOnFocusRestoreTimer()
{
    if (!g_hwndMain || !IsWindow(g_hwndMain)) return;
    GmDevRestoreGameFocus();
    if ((LONG)(GetTickCount() - g_gmdevFocusRestoreUntil) >= 0) KillTimer(g_hwndMain, 0x474D);
}
#endif
