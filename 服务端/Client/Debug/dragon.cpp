#include "stdafx.h"
#include <Stdio.h>
#include <Process.h>
#include <Direct.h>
#include "resource.h"
#include "dragon.h"
#include "math.h"

#include "gameproc.h"
#include "network.h"
#include "map.h"
#include "char.h"
//#include "FPS.h"
#include "object.h"

#include "Hong_Sprite.h"
#include "Hong_Light.h"
#include "Hong_Sub.h"

#include "Hangul.h"
//#include "Menudef.h"
#include "Menu.h"
#include "MenuStartSet.h"
#include "DirectSound.h"
#include "Effect.h"
#include "LineCommand.h"
#include "Tool.h"
#include "GmDevMenu.h"
#ifdef GM_DEV_BUILD
#include "GmDevPanel.h"
#include "GmDevMap.h"
#include "GmDevTeleport.h"
#endif
#include "GmDevMerc.h"
#ifdef GM_DEV_BUILD
extern bool GmDevFocusLoginEditOnMainFocus();
extern void GmDevRestoreGameFocus();
extern void GmDevOnFocusRestoreTimer();
extern void GmDevScheduleFocusRestore();
#endif
#include "ItemTable.h"
#include "Midi.h"
#include "MouseCursor.h"
#include "SkillTool.h"
#include "Skill.h"
#include "House.h"
#include "CharDataTable.h"
#include "Item.h"
#include "SmallMenu.h"
#include "Counseler.h"
#include "NPC_Pattern.h"
#include "Music.h"
//1206 zhh
#include "CReadArgument.h"
#include "ClientLayout.h"
#include "WideStartUi.h"
#include "FrameMgr.h"
#include "LottoMgr.h"//soto-030501
//< CSD-CN-031215
#include "SecuritySystem.h"
//> CSD-CN-031215
extern SMENU    SMenu[ MAX_MENU];		// startmenu.cpp
extern NPC_INFO g_infNpc[MAX_CHARACTER_SPRITE_]; // CSD-030419
extern int ListenCommand;		// network.cpp
extern void DoQuickmemoryByKeyInput(const int iInputKey,bool bIsDikCheck);

///////////////////////////////////////////////////////////////////////////////
// Global Variables:
HWND				g_hwndMain;
HINSTANCE			g_hInstance;
	
GAMEINFO			g_GameInfo;
	
TCHAR				g_szTitle[ MAX_LOADSTRING ];
TCHAR				g_szWindowClass[ MAX_LOADSTRING ];
TCHAR				g_szCWD[ _MAX_PATH ];
TCHAR				g_szInfoFile[ _MAX_PATH ];
	
BOOL				g_bIsActive = FALSE;
//////////// 0309 lkh 추가 //////////////
BOOL				g_bCommandMode = CM_COMMAND;
	
DIRECTDRAWINFO		g_DirectDrawInfo = {0,};
CHARACTERLIST		g_CharacterList;

	
POINT				g_pointMouse, g_pointFuzz;
long				g_pointMouseX, g_pointMouseY;
int g_WindowOuterW = CLIENT_BASE_WIDTH;
int g_WindowOuterH = CLIENT_BASE_HEIGHT;
ClientLayout g_ClientLayout = { CLIENT_BASE_WIDTH, CLIENT_BASE_HEIGHT, CLIENT_BASE_WIDTH, CLIENT_BASE_HEIGHT };
int					g_nLButtonState, g_nRButtonState;
int					g_nLDButtonState, g_nRDButtonState;
int					g_nOldLButtonState, g_nOldRButtonState;
int					g_nSensitivity = 0;		// 마우스감도를 Setting한다. 
int					LButtonDownIng, RButtonDownIng;

DWORD				g_CurrentTime;			// 서버에서 알려준 현재 시간.
DWORD				g_ClientTime;			// GameProc()에서 계속적으로 Check 한다. 
DWORD				g_ServerClientTimeGap;

DWORD				g_curr_time;			//  서버에서보내주는 현재의 시간. 초단위..
DWORD				g_packet_recv_send_checktime;

///////////////// 0311 lkh 추가 /////////////////
int					g_Operator_Function;	//운영자용 효과 구현을 위한 스위칭 변수



char IIDD[MAX_PATH]= {0,};
char PPWW[MAX_PATH]= {0,};


int CheckSumError;	
	
// ------------------- khs 0804
char			   *g_DestBackBuf, *g_OldDestBackBuf;
int					Mox, Moy;		// 마우스의 Map의 절대좌표.
int					Mapx, Mapy;		// 현재보여지는 맵의 시작절대좌표.
int					MapTx, MapTy;	// 현재보여지는 맵의 시작절대좌표.
LPCHARACTER         Hero = NULL;			// 주인공의 Point..
//------------------------------
int					QuitFlag = false;

DWORD  g_RecvBytes, g_SendBytes;

bool				MouseCursorOnOff = true;
DWORD				g_Inside;

int					NowLoading;


	
///////////////////////////////////////////////////////////////////////////////
// Function prototypes.
ATOM				MyRegisterClass( HINSTANCE );
BOOL				InitInstance( HINSTANCE, int );
BOOL				InitApplication( HINSTANCE, LPSTR );
void				ExitApplication( void );
void				ParseCommandLine( LPSTR );
	
void				SetCurrentWorkingDirectory( void );
char*				GetCurrentWorkingDirectory( void );
void				SetInfoFile( void );
char*				GetInfoFile( void );
char*				EatFrontWhiteChar( char* );
char*				EatRearWhiteChar( char* );
BOOL				ShowErrorMessage( char* lpszMessage );
	
BOOL				LoadGameInfo( void );
	
LRESULT CALLBACK WndProc(HWND, UINT, WPARAM, LPARAM);
void CALLBACK TimerProc(HWND hWnd, UINT nMsg, UINT nTimerid, DWORD dwTime); // CSD-CN-031215
	
/////////////// 0128 이규훈 /////////////////	
bool  g_Volume_Off=0;
	
/////////////// 0126 이규훈 /////////////////	
short int	g_Current_Volume=100;	//현재의 사운드 볼륨(0~100사이값)
short int	g_To_Volume		=100;	//변환되어야 하는 (최종적으로) 목표 사운드 볼륨
short int	g_Change_Volume	=0;		//볼륨 수치 변환치(-+ 변화값->Fade Out/In)
	
extern void InitMoveVariablesSetting( void );
extern void		ItemRead();	
extern void PutStartLodingImg( );		// 0127 YGI
			
#include "Path.h"
			
char nOldVal[MAX_PATH];
			
			
int recvAttackResultCount;
FILE *keyplayfp;
FILE *keykeyplayfp;
			
			
bool g_bIsChristmas = false;
			
///////////////////////////////////////////////////////////////////////////////
// Functions.
			
//lsw		
extern char explain_tactics[13][20];
extern char FightTeam[5][13];
extern char NationName[8][20];			// 010227 YGI
// thai2 YGI
extern char	subFarmType[20][25];
extern char	subMineType[20][25];
extern char	subHubType[20][25];

//________________________ // 010904 LTS
extern bool InitNation();
extern void CloseNation();
extern void InitHorseAniTable();		// LTS HORSERIDER
//________________________ // 010904 LTS
			
			
static int FirstCheck = 0;
static char s_szCheckCode[] = "87021595-E214-4061-8E40-98BD9AAED844"; // CSD-CN-031215

HWND g_hMultiDlg = NULL;
CSecuritySystem g_sysSecurity; // CSD-CN-031215
UINT g_idSafeTimer = 0; // CSD-CN-031215
			
//---------------------------------------------------------------------------------------------
//  게임을	실행하기전 화일이름의 변동이라든가 자동패치로 못하고 프로그램적으로
//  처리해야 하는 것을 여기서 처리한다. 
//---------------------------------------------------------------------------------------------
void BeforeExe( LPSTR lpCmdLine ) // thai2 YGI
{	//< CSD-030324			

	int i,j;	
	int c = 0;	

	if( !FirstCheck)
	{		
		for(int ii=0;ii<13; ii++)
		{
			char *temp = lan->OutputMessage(9,ii+451);
			if( strlen( temp ) >= 20 ) JustMsg( "1 : %d", strlen( temp ) );
			sprintf(explain_tactics[ii],"%s",lan->OutputMessage(9,ii+451));
		}
		
		for(ii=0;ii<5; ii++)
		{
			char *temp = lan->OutputMessage(9,ii+441);
			if( strlen( temp ) >= 13 ) JustMsg( "2: %d", strlen( temp ) );
			
			sprintf(FightTeam[ii],"%s",lan->OutputMessage(9,ii+441));
		}
		
		for(ii=0;ii<8; ii++)
		{
			char *temp = lan->OutputMessage(9,ii+421);
			if( strlen( temp ) >= 20 ) JustMsg( "3: %d", strlen( temp ) );
			sprintf(NationName[ii],"%s",lan->OutputMessage(9,ii+421));
		}
		// 010314 KHS
		for (ii = 0; ii < MAX_CHARACTER_SPRITE_; ++ii)
		{	//< CSD-030419
			char* temp = lan->OutputMessage(4, ii + 201);
			if (strlen(temp) >= 40) 
			{
				JustMsg("4: %d", strlen(temp));
			}
			
			sprintf(g_infNpc[ii].szName, "%s", lan->OutputMessage(4, ii + 201));
		}	//> CSD-030419
		
		for(ii=0;ii<20; ii++)
		{
			char *temp = lan->OutputMessage(4,ii+401);
			if( strlen( temp ) >= 25 ) JustMsg( "5: %d", strlen( temp ) );
			sprintf(subFarmType[ii],"%s",lan->OutputMessage(4,ii+401));
		}
		
		
		for(ii=0;ii<8; ii++)
		{
			char *temp = lan->OutputMessage(4,ii+421);
			if( strlen( temp ) >= 25 ) JustMsg( "6: %d", strlen( temp ) );
			sprintf(subMineType[ii],"%s",lan->OutputMessage(4,ii+421));
		}
		
		
		for(ii=0;ii<11; ii++)
		{
			char *temp = lan->OutputMessage(4,ii+121);
			if( strlen( temp ) >= 25 ) JustMsg( "7: %d", strlen( temp ) );
			sprintf(subHubType[ii],"%s",lan->OutputMessage(4,ii+121));
		}
		
		for(int j=0;j<MAX_LINE_COMMAND_; j++)//010216 lsw 라인 커멘드 / 뒤에 명령어들  501 번부터 시작
		{
			char *temp = lan->OutputMessage(9,j+501);
			if( strlen( temp ) >= 35 ) JustMsg( "8: %d, %d", strlen( temp ), j );
			sprintf(LC[j].reserved,"%s" ,lan->OutputMessage(9,j+501));
		}
		FirstCheck = 1;
	}

	g_pBill = new CClientBill(lpCmdLine);
	
#ifdef _DEBUG//이부분은 디버깅 용으로 어떤 인자값이 넘어 왔는지 보여줍니다. 물론 배포할때는 빼야 합니다
	g_pBill->DisplayAllCommand();
#endif

#ifdef _MAPOBJECT_DIRECTORY_CHANGE_

	_mkdir("./object/0" );
	_mkdir("./object/2" );
	_mkdir("./object/3" );
	_mkdir("./object/4" );
	_mkdir("./object/5" );
	_mkdir("./object/6" );
	_mkdir("./object/7" );

	c = ReturnFileNumber("./object/Sung_Tile_00/" );
	c += ReturnFileNumber("./object/K_Sung2/" );
	c += ReturnFileNumber("./object/Ma-In/" );
	c += ReturnFileNumber("./object/Source/" );
	c += ReturnFileNumber("./object/Ice-w01/" );
	c += ReturnFileNumber("./object/Firedun1/" );
	c += ReturnFileNumber("./object/ManDun1/" );

	if( c )
	{
		JustMsg(lan->OutputMessage(6,1)   );//010215 lsw
		JustMsg( lan->OutputMessage(6,2)  );//010215 lsw
	}

	Dir2DirCopy("./object/Sung_Tile_00/",	"./object/2/" );
	Dir2DirCopy("./object/K_Sung2/",		"./object/7/" );
	Dir2DirCopy("./object/Ma-In/",			"./object/0/" );
	Dir2DirCopy("./object/Source/",			"./object/6/" );
	Dir2DirCopy("./object/Ice-w01/",		"./object/3/" );
	Dir2DirCopy("./object/Firedun1/",		"./object/4/" );
	Dir2DirCopy("./object/ManDun1/",		"./object/5/" );

	if( c )
	{
		JustMsg( lan->OutputMessage(6,3) );//010215 lsw
	}
				
	FILE *fp = Fopen( "./object/7/0277.csp", "rb" );
	if( fp )	
	{			
		fclose(fp);			
		JustMsg( lan->OutputMessage(6,4)  );//010215 lsw
		for( i = 277 ; i <= 798 ; i ++)
		{						
			char temp[ FILENAME_MAX];
			char temp1[ FILENAME_MAX];
													
			for( j = 0 ; j < 10 ; j ++)
			{										
				if( j == 0 )
				{								
					sprintf( temp, "./object/7/%04d.csp", i );
					sprintf( temp1, "./object/7/%04d.csp", i+7000 );
				}								
				else								
				{										
					sprintf( temp, "./object/7/%04d%02d.csp", i,j );
					sprintf( temp1, "./object/7/%04d%02d.csp", i+7000,j );
				}									
				rename( temp, temp1 );
			}									
		}											
	}			
#endif
}			

// task-40: legacy fixed delays (autopatch settle + Winsock teardown/reinit waits)
// were the second-largest cold-start cost after the synchronous sound preload.
// Default path reduces them; DR_LEGACY_BOOT_DELAYS=1 restores the original values.
int DrBootDelay( int legacyMs )
{
	static int s_legacy = -1;
	if ( s_legacy < 0 )
	{
		char v[8] = {0};
		s_legacy = ( GetEnvironmentVariableA( "DR_LEGACY_BOOT_DELAYS", v, sizeof(v) ) > 0 && v[0] == '1' ) ? 1 : 0;
	}
	if ( s_legacy ) return legacyMs;
	return ( legacyMs > 50 ) ? 20 : legacyMs;
}

static DWORD g_drBootT0 = 0;
static void BootTrace(const char* what)
{
	char buf[160];
	DWORD now = timeGetTime();
	sprintf(buf, "%s dt=%lu", what, (unsigned long)(now - g_drBootT0));
	WideTrace("BOOT", buf);
}
extern int LoadHackingToolName();
int APIENTRY WinMain( HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow )
{
	WideDisplay_EnableDpiAwareness();
	g_drBootT0 = timeGetTime();
	BootTrace("winmain-entry");
	::Sleep( DrBootDelay(1000) );//오토패치의 패치 때문에 1초 정도의 딜레이를 줍니다. (task-40: reduced; DR_LEGACY_BOOT_DELAYS=1 restores)

	BootTrace("after-sleep-1000");
#ifndef _DEBUG
	if (g_sysSecurity.GetDragonHwnd() != NULL)
	{   //< PowerZ-030116
		MessageBox(NULL, "Can Not Run Program", "Run Error", NULL);
        return FALSE;
	}	//> PowerZ-030116
#endif

	MSG		msg = {0,};
#ifndef _DEBUG	// 031110 YGI
	EXCEPTION_POINTERS* pException = NULL;//020508 lsw	
	__try	//020514 lsw
	{
#endif

	g_CrashLog.Init(OUTPUT_JUST_FILE,"ClientCrash");//모드 셋팅 기록 될 파일의 고유 이름입니다.
	g_DBGLog.Init(OUTPUT_JUST_FILE,"CustomerService");//모드 셋팅 기록 될 파일의 고유 이름입니다.
	
	CrackMgr.SetInitClock();//030319 lsw
	CrackMgr.InitCrackMgr();
	
	if(!CrackMgr.StartCrackThread())
	{
		MessageBox(NULL,"Can Not Run Program. Call to A/S Center","Init Error",NULL);
		return false;
	}
	
	BootTrace("after-crack-start");
	if(!LoadLanguageText())
	{
		MessageBox(NULL,"Loading Language Pack Error","LanguagePack",NULL);
		return false;
	}

	if(!LoadHackingToolName()) 
	{
		g_DBGLog.Log(LOG_LV1,"Hacking tool check file unavailable; continuing in local compatibility mode.");
	}
	//< CSD-CN031215
	FILE *fpAP = Fopen("DragonRaja.b", "rb" );
	
	if (fpAP != NULL)
	{	
		fclose(fpAP);
		Sleep(300);
		remove("DragonRaja.exe");
		Sleep(300);
		rename("DragonRaja.b", "DragonRaja.exe");
		MessageBox( NULL, lan->OutputMessage(6,6), "DragonRaja", MB_OK );//010215 lsw
		ExitApplication(EA_BEFORE_EXE2);
		return false;
	}
	//> CSD-CN031215
	BootTrace("before-InitApplication");
	if ( !InitApplication( hInstance, lpCmdLine ) )
	{
		g_DBGLog.Log(LOG_LV1,"Application Init Failed");
	 	return	FALSE;
	}
	BootTrace("after-InitApplication");
	if ( !InitInstance( hInstance, nCmdShow ) )
	{	
		g_DBGLog.Log(LOG_LV1,"Instance Init Failed");
	 	return	FALSE;
	}
	//< CSD-040224
#ifndef _DEBUG
	#if defined (KOREA_LOCALIZING_)
		if (!g_sysSecurity.CheckFileName("dragonraja.bin"))
		{
			ExitWindows(EWX_SHUTDOWN, 0);
			return FALSE;
		}
	#endif
/*	
	#ifndef KOREA_LOCALIZING_
		const int nError = g_sysSecurity.Connect(g_hwndMain);
	
		if (nError != 1)
		{
			MessageBox(NULL, VA("Connect Error!\nERR.CODE.00%d!", nError), "Run Error", NULL);
			return FALSE;
		}
	
		g_idSafeTimer = SetTimer(g_hwndMain, 24, 1000, TimerProc);
		
		if (g_idSafeTimer == 0)
		{
			return FALSE;
		}
	#endif
*/
#endif
	//> CSD-040224
	//< CSD-TEST : SafeMeme 테스트
	/*
	const int nError = g_sysSecurity.Connect(g_hwndMain);

	if (nError != 1)
	{
		MessageBox(NULL, VA("Connect Error!\nERR.CODE.00%d!", nError), "Run Error", NULL);
		return FALSE;
	}

	g_idSafeTimer = SetTimer(g_hwndMain, 24, 1000, TimerProc);
	
	if (g_idSafeTimer == 0)
	{
		return FALSE;
	}
	*/
	//> CSD-TEST
	BootTrace("after-InitInstance");
	BeforeExe(lpCmdLine);
	
	BootTrace("after-BeforeExe");
	if ( !InitDirectDraw( g_hwndMain, &g_DirectDrawInfo ) )
	{	
		g_DBGLog.Log(LOG_LV1,"DDraw Init Failed");
	 	return	FALSE;
	}	
	BootTrace("after-InitDirectDraw");
	if ( InitDirectInput( g_hwndMain, g_hInstance, g_bIsActive ) != DI_OK )
	{		
		g_DBGLog.Log(LOG_LV1,"DInput Init Failed");
	 	return	FALSE;
	}
	BootTrace("after-InitDirectInput");
	if ( !EWndMgr.InitEditWnd())//021001 lsw
	{
		g_DBGLog.Log(LOG_LV1,"EditWnd Init Failed");
		return	FALSE;
	}

	BootTrace("after-InitEditWnd");
	// Sprite effects write to the 16-bit logic canvas, not the desktop surface.
	InitSpriteTransTable( g_DirectDrawInfo.lpDirectDrawSurfaceBack );

	g_DestBackBuf = GetSurfacePointer( g_DirectDrawInfo.lpDirectDrawSurfaceBack );
	EraseScreen( &g_DirectDrawInfo, (WORD)RGB( 0xff, 0xff, 0xff ) );
	PutStartLodingImg( );
	FlipScreen( &g_DirectDrawInfo );
	
	BootTrace("after-splash-flip");
	LoadSoundList();
	RenameSoundFile();
	
	if( SysInfo.effect )
	{
		InitSfxAsync( g_hwndMain );
	}

	BootTrace("after-LoadSoundList-InitSfx");
	LoadConditionTable();
	
	BootTrace("after-LoadConditionTable");
	if (!LoadEffect())
	{
		MessageBox(NULL,"Loading Effect Error","Effect Data", NULL);
		return false; 
	}

	BootTrace("after-LoadEffect");
	if (!LoadMagicTable2())
	{
		MessageBox(NULL,"Loading Magic Error","Magic Data", NULL);
		return false; 
	}
	////////////////////// SoundUp LKH 추가 ////////////////////////
	BootTrace("after-LoadMagicTable2");
	LoadBGESoundTable();		//배경 효과 이펙트음 테이블 읽어 오기

	BootTrace("after-LoadBGESoundTable");
	LoadSmallMapBack();

	BootTrace("after-LoadSmallMapBack");
	ViewTipsLoad( 0 );
	 	
	BootTrace("after-ViewTipsLoad");
	HangulOutputArea( 0, SCREEN_WIDTH-1, 0, SCREEN_HEIGHT-1 );
	LoadHangulEnglishFont( "./data/han.fnt", "./data/eng.fnt" );
	MakergbTable();		
	BootTrace("after-Hangul-fonts-rgbtable");
	LoadLevelExpTable();
	BootTrace("after-LoadLevelExpTable");
	LoadCursorAni();	
	BootTrace("after-LoadCursorAni");
	LoadMouseCursor( "Cursor.Spr" );

	//010928 lsw
	BootTrace("after-LoadMouseCursor");
	LoadChatImage();

	BootTrace("after-LoadChatImage");
	if(!LoadItemTableData())//021111 lsw
	{
		g_DBGLog.Log(LOG_LV1,"ItemTableData Init Failed");
		return false;
	}

	BootTrace("after-LoadItemTableData");
	if (checkbeta=='1')
	{	//< CSD-031030
		if (!g_mgrLimit.Load("./data_b5/AbilityLimit.bin"))
		{
			if (!g_mgrLimit.Load("./data/AbilityLimit.bin"))
			{
				MessageBox(NULL,"Loading LimitData Error","Limit Data", NULL);
				return false; 
			}
		}
	}	//> CSD-031030
	else
	{
		if (!g_mgrLimit.Load("./data/AbilityLimit.bin"))
		{
			MessageBox(NULL,"Loading LimitData Error","Limit Data", NULL);
			return false; 
		}
	}
	//> CSD-021015
	BootTrace("after-g_mgrLimit");
	if (!InitNation()) 
	{
        MessageBox(NULL,"Loading NationData Error","Nation Data",NULL);
		return false; 
	}
	//________________________________________________________________ // 010904 LTS

	BootTrace("after-InitNation");
#ifdef USE_PROFILER	// 031013 kyo
	g_ProFileMgr.Init();
	g_ProFileMgr.AddCounter("GameProc", "GameProc" );
	g_ProFileMgr.AddCounter("GameProc", "Protocol" );
	g_ProFileMgr.AddCounter("GameProc", "Input" );
#endif 

#ifndef LIGHT_VERSION_
	InitHorseAniTable();		// LTS HORSERIDER
#endif
	BootTrace("after-InitHorseAniTable");

MAIN_MENU_:

	BootTrace("before-LoadMenuData0");
	LoadMenuData( 0 );
	BootTrace("after-LoadMenuData0");
	LoadMenuData( 4 );
	BootTrace("after-LoadMenuData4");
	StartMenuSetting();
	BootTrace("after-StartMenuSetting");
	WideStartUi_Enter();      //게임을 시작하기 전에 메뉴 구조체들을 초기화  GamePorc() 전에 호출MenuSetting();      //게임을 시작하기 전에 메뉴 구조체들을 초기화  GamePorc() 전에 호출
	
	BootTrace("after-WideStartUi_Enter");
	PlayBackMusic( g_hwndMain, 0 );
	
	BootTrace("after-PlayBackMusic");
	CursorNo( 1 );

	struct tm *today;
	time_t lTime;
	time( &lTime );
	today = localtime( &lTime );
	//Log( "Packet받음.txt", "%02d:%02d  %d", today->tm_min, today->tm_sec, addlen );
	if( today->tm_mon == 11 && ( today->tm_mday == 24 ||  today->tm_mday == 25  ))  
	{
		g_bIsChristmas = true;
	}

	// 0811 NPC KHS
	BootTrace("before-LoadNPCAccessTable");
	LoadNPCAccessTable();
	g_FrameMgr.InitTime();
	BootTrace("after-LoadNPCAccessTable");
	while( TRUE )
	{
		if (PeekMessage(&msg, NULL, 0, 0, PM_NOREMOVE))
		{
			if (!GetMessage(&msg, NULL, 0, 0 )){break;}
			
			// soto-030602 자식 대화상자에. Tab키를 먹이자.
			if(g_hMultiDlg)
			{
				if ( IsDialogMessage(g_hMultiDlg, &msg) == FALSE )
				{
					TranslateMessage(&msg);
					DispatchMessage(&msg);
				}
			}
			else
			{
				TranslateMessage(&msg);
				DispatchMessage(&msg);
			}
		}
		else
		{
#ifdef ALT_TAB_BLOCK
			if (g_DirectDrawInfo.lpDirectDraw==NULL)		// 엑티브는 되었지만 서페이스가 없다	// LTS 020725
			{
				SetFocus2(HWND_GAME_MAIN);//021001 lsw
				ShowWindow(g_hwndMain,SW_RESTORE);
				UpdateWindow(g_hwndMain);
			}
#endif
			if( !StartMenuProc( &g_DirectDrawInfo ))
			{
				PostMessage(g_hwndMain, WM_CLOSE, 0, 0);
				goto END_;
			}
			{
				static bool bootFirstMenuFrame = false;
				if( !bootFirstMenuFrame ) { bootFirstMenuFrame = true; BootTrace("first-StartMenuProc-done"); }
			}

			if (QuitFlag == SWD_QUIT || QuitFlag == SWD_LOGON) 
			{
				goto END_;
			}
			if( SMenu[MN_MAININTERFACE].bActive == TRUE ) 
			{
				goto START_GAME_;
			}
		}
	}
	goto END_;		
					
START_GAME_:		
					
	WideTrace("START_GAME", "START_GAME_ before MenuSetting");
	MenuSetting();	
	WideTrace("START_GAME", "MenuSetting done; snap camera");
	// Entering the world via recent/character selection leaves g_Map.x/y at 0.
	// SetView only advances one tile per rendered frame, so actors were culled
	// for ~120 slow frames while the camera crawled to the hero. Snap it once
	// to the hero before the first game frame.
	g_WideSnapViewPending = true;
	if( Hero != NULL && (Hero->position.x != 0 || Hero->position.y != 0) )
	{
		StartSetView( Hero );
		g_WideSnapViewPending = false;
	}
	WideTrace("START_GAME", "camera snap requested; SendAllReady");
	SendAllReady();	
	// 팁보기 저랩은 기본으로 보이게 한다.  0818 khs
	// 010205 KHS
	if( SCharacterData.nLevel < 8 )  ViewTipToggle = 1;
					
	double		StartTime, Duration;
	StartTime = timeGetTime( );
	ListenCommand = CMD_NONE;
	while( 1 )			
	{						
		Duration = timeGetTime( ) - StartTime;	// 5초를 기다린다. 
		if ( Duration > 1000 )
		{			
			break;	
		}			
					
		if ( ProtocolProc( &connections ) < 0 )	break;
	}				
					
	InitBytesRoutine();	// 
	YouCanHeroActionProc =0; YouCanViewTipsCheck  = 0;

	CLottoMgr::Create();//soto-030501
	g_FrameMgr.InitTime();


	while( TRUE )
	{
		if (PeekMessage(&msg, NULL, 0, 0, PM_NOREMOVE ))//PM_NOREMOVE
		{
			if (!GetMessage(&msg, NULL, 0, 0 )){break;}
			TranslateMessage(&msg); 
			DispatchMessage(&msg);
		}
		else
		{

#ifdef ALT_TAB_BLOCK
			if (g_DirectDrawInfo.lpDirectDraw==NULL)		// 엑티브는 되었지만 서페이스가 없다	// LTS 020725
			{
				SetFocus2(HWND_GAME_MAIN);//021001 lsw
				ShowWindow(g_hwndMain,SW_RESTORE);
				UpdateWindow(g_hwndMain);
			}
#endif
			if (!GameProc(&g_DirectDrawInfo))
			{
				PostMessage(g_hwndMain, WM_CLOSE, 0, 0);
				goto END_;
			}

			if (QuitFlag == SWD_QUIT || QuitFlag == SWD_LOGON) 
			{
				goto GOTO_MAIN_MENU_;			//0201 YGI
			}
		}
	}		


	goto END_;
			
GOTO_MAIN_MENU_:
	ReStartMenu( );
	pMusic->Stop();
	Release( &connections );				// Release()호출..
	FreeTOI();
	DestroyRoofHeader( &g_RoofHeader );			
	DestroyEventList();							
	FreeMapSource();							
	DestroyItemList();
	FreeCharacterSpriteDataAll( 0, MAX_CHARACTER_SPRITE_ );	
	DestroyCharacterListExceptHero();

	CLottoMgr::Destroy();//soto-030501

	goto MAIN_MENU_;

#ifndef _DEBUG	// 031110 YGI
	}
	__except((pException = GetExceptionInformation()) != NULL ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH)//020508 lsw
	{
		extern void CaptureClientCrash(EXCEPTION_POINTERS* exception);
		CaptureClientCrash(pException);
		::DumpException( pException, "Exception Raised on WinMain()");		
	}
#endif

END_:
	CloseNation(); // 010904 LTS	//메인메뉴에 위치하게 되면 Closenation이 계속호출된다.. 
									//g_pNation이 계속 지워진다. 
	ExitApplication(EA_NORMAL);
	return msg.wParam;
}

ATOM
MyRegisterClass( HINSTANCE hInstance )
{
	WNDCLASSEX	wcex;

	wcex.cbSize			= sizeof( WNDCLASSEX );
	wcex.style			= CS_HREDRAW | CS_VREDRAW | CS_DBLCLKS;
	wcex.lpfnWndProc	= ( WNDPROC )WndProc;
	wcex.cbClsExtra		= 0;
	wcex.cbWndExtra		= 0;
	wcex.hInstance		= hInstance;
	wcex.hIcon			= LoadIcon( hInstance, ( LPCTSTR )IDI_DRAGON );
	wcex.hCursor		= NULL;// LoadCursor( NULL, IDC_ARROW );
	wcex.hbrBackground	= ( HBRUSH )( COLOR_WINDOW + 1 );
	
	//acer7
#ifdef GM_DEV_BUILD
	// M1 GM shell: only the new Chinese top menu (IDR_GM_DEV); the legacy
	// IDC_DRAGON / IDR_GM menus are not loaded by the GM build.
	if (SysInfo.enable_menu)
	{
		wcex.lpszMenuName = (LPCSTR)IDR_GM_DEV;
	}
	else
	{
		wcex.lpszMenuName = NULL;
	}
#else
	if( SysInfo.enable_menu ) 
	{
		if( SysInfo.notdead )
		{
			wcex.lpszMenuName	= ( LPCSTR )IDC_DRAGON;
		}
		else
		{
			wcex.lpszMenuName	= ( LPCSTR )IDR_GM;
		}
	}
	else 
	{
		wcex.lpszMenuName	= NULL; 
	}
#endif

	wcex.lpszClassName	= g_szWindowClass;
	wcex.hIconSm		= LoadIcon( wcex.hInstance, ( LPCTSTR )IDI_SMALL );

	return	RegisterClassEx( &wcex );
}

static void UpdateWindowPresentationRect(HWND window)
{
	RECT rect;
	if (!GetClientRect(window, &rect)) return;
	POINT a = {rect.left, rect.top}, b = {rect.right, rect.bottom};
	if (!ClientToScreen(window, &a) || !ClientToScreen(window, &b)) return;
	SetRect(&g_DirectDrawInfo.rectPrimarySurface, a.x, a.y, b.x, b.y);
}

BOOL
InitInstance( HINSTANCE hInstance, int nCmdShow )
{
	HWND		hWnd;
	int			cx, cy;
	int         nStyle = 0;

	g_hInstance = hInstance;

	switch( SysInfo.dx )
	{
		case 0 :	nStyle = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;	break;
		case 1 :	nStyle = WS_POPUP;		break;
	}
	if( g_WideFullscreenRequested ) nStyle = WS_POPUP;

	if( GetSysInfo( SI_GAME_MAKE_MODE ) == 0 )
		if(FindWindow("DRAGONRAJA_CLASS","DragonRaja Online")){ return FALSE; }

	int winX = CW_USEDEFAULT, winY = CW_USEDEFAULT;
	if (SysInfo.dx == 0 && !g_WideFullscreenRequested)
	{
		RECT rc = { 0, 0, g_WindowOuterW, g_WindowOuterH };
		BOOL hasMenu = FALSE;
#ifdef GM_DEV_BUILD
		// Keep the native 1280x720 client area below the new GM menu bar.
		if (SysInfo.enable_menu) hasMenu = TRUE;
#endif
		AdjustWindowRectEx(&rc, nStyle, hasMenu, 0);
		cx = rc.right - rc.left;
		cy = rc.bottom - rc.top;
	}
	else
	{
		cx = SCREEN_WIDTH;
		cy = SCREEN_HEIGHT;
	}

	if( g_WideFullscreenRequested )
	{
		MONITORINFO wmi; wmi.cbSize = sizeof(wmi);
		if( GetMonitorInfoA(MonitorFromPoint(POINT{0,0}, MONITOR_DEFAULTTOPRIMARY), &wmi) )
		{
			winX = wmi.rcMonitor.left; winY = wmi.rcMonitor.top;
			cx = wmi.rcMonitor.right - wmi.rcMonitor.left;
			cy = wmi.rcMonitor.bottom - wmi.rcMonitor.top;
		}
		// Keep g_ClientLayout at 1280x720. The larger window is a stretched view.
		g_ClientLayout.width = CLIENT_BASE_WIDTH; g_ClientLayout.height = CLIENT_BASE_HEIGHT;
		g_ClientLayout.worldWidth = CLIENT_BASE_WIDTH; g_ClientLayout.worldHeight = CLIENT_BASE_HEIGHT;
	}
	hWnd = CreateWindow( g_szWindowClass,
						 g_szTitle,
						 nStyle,
						 winX, winY,
						 cx,
						 cy,
						 NULL,
						 NULL,
						 hInstance,
						 NULL );
	if ( !hWnd )
	{
		return	FALSE;
	}
	
	g_hwndMain = hWnd;
	
	ShowWindow( hWnd, nCmdShow );
	UpdateWindow( hWnd );

	if (SysInfo.dx == 0)
	{
		UpdateWindowPresentationRect(hWnd);
	}

	return	TRUE;
}	

BOOL
InitApplication( HINSTANCE hInstance, LPSTR lpCmdLine )
{	
	ModeSetting( g_hwndMain, hInstance);
	if( SysInfo.result == 999 ) return FALSE;
	ParseCommandLine(lpCmdLine);
	
	MakeSizeofSOU2();	
	
	
	LoadString( hInstance, IDS_APP_TITLE, g_szTitle, MAX_LOADSTRING);
	LoadString( hInstance, IDC_DRAGONRAJA_CLASS, g_szWindowClass, MAX_LOADSTRING );
	MyRegisterClass( hInstance );
	
//	ParseCommandLine( lpCmdLine );
	srand( ::timeGetTime() );
	
	SetCurrentWorkingDirectory();
	SetInfoFile();
	extern void InitializeClientCrashCapture();
	InitializeClientCrashCapture();
	
	if ( !LoadGameInfo( ) )
	{
		return	FALSE;
	}

	pMusic->Stop();

	CoInitialize( NULL );
	if ( !::Initialize() )
	{
		return	FALSE;
	}
	g_pointMouseX = SCREEN_WIDTH / 2;
	g_pointMouseY = SCREEN_HEIGHT / 2;
	g_nLButtonState = g_nRButtonState = g_nOldLButtonState = g_nOldRButtonState = STATE_BUTTON_RELEASED;
	g_nSensitivity = 0;
	
	return	TRUE;
}	

void ExitApplication( const eExitAppType eEAType )
{
	CrackMgr.StopCrackThread();

	SendLogOut();
	GameEndFree();

	::Release( &connections );
	
	EndLoadCharSpriteDataThread();
	DestroyCharacterList( &g_CharacterList );
	CleanupDirectDraw( &g_DirectDrawInfo );
	StopBackMusic( g_hwndMain );
	FreeSfx();
	CoUninitialize( );
	FreeAllOfMenu();		// 0927 YGI
	DeleteAllSkillData();
	pMusic->Stop();
	if(EA_NORMAL != eEAType)
	{
		g_DBGLog.Log(LOG_LV1,"ExitApplication Call(%d)",eEAType);
	}

	if( CheckSumError ) 
	{
		JustMsg( "Found corrupted or tampered files while loading. \nExiting program. [%d]", CheckSumError);
	}

	FreeItemTable();

	delete g_pBill;
	delete lan;

	exit(0);
}
	
void ApplyWindowOuterSize(int outerMode)
{
	(void)outerMode;
	// B2 exposes one native-pixel profile. Scaled 4:3 presets are retired;
	// borderless fullscreen and runtime-selected profiles belong to later batches.
	g_WindowOuterW = ClientWidth();
	g_WindowOuterH = ClientHeight();
}

void MapClientToLogic(int* px, int* py)
{
	if (!px || !py) return;
	if( WideStartUi_IsActive() )
	{
		int tw = 1280, th = 720, ox = 0, oy = 0;
		WideStartUi_GetTargetSize( &tw, &th );
		WideStartUi_GetOffset( &ox, &oy );
		RECT frame;
		if( !GetClientRect( g_hwndMain, &frame ) ) return;
		const int cw = frame.right - frame.left, ch = frame.bottom - frame.top;
		if( cw <= 0 || ch <= 0 ) return;
		int x = *px, y = *py;
		if( x < 0 ) x = 0; if( y < 0 ) y = 0;
		if( x >= cw ) x = cw - 1; if( y >= ch ) y = ch - 1;
		// First scale the physical client into the fixed 1280x720 frame, then
		// apply the B5 800x600 stage offset (240,60). Do not use SCREEN_WIDTH
		// here: WideStartUi temporarily sets the layout to 800x600 while drawing.
		*px = (int)( (long)x * tw / cw ) - ox;
		*py = (int)( (long)y * th / ch ) - oy;
		return;
	}
	if (g_DirectDrawInfo.bFullscreen) return;
	RECT bounds;
	if (!GetClientRect(g_hwndMain, &bounds)) return;
	const int width = bounds.right - bounds.left;
	const int height = bounds.bottom - bounds.top;
	if (width <= 0 || height <= 0) return;

	int x = *px;
	int y = *py;
	if (x < 0) x = 0;
	if (y < 0) y = 0;
	if (x >= width) x = width - 1;
	if (y >= height) y = height - 1;

	*px = (int)((long)x * SCREEN_WIDTH / width);
	*py = (int)((long)y * SCREEN_HEIGHT / height);
}

void ParseCommandLine( LPSTR lpCmdLine )
{	
	while ( lpCmdLine[ 0 ] == '-' || lpCmdLine[ 0 ] == '/' )
	{
		lpCmdLine++;
	
		switch ( *lpCmdLine++ )
		{
		case	'f':
		case	'F':
			SysInfo.dx = 0;
			g_DirectDrawInfo.bFullscreen = FALSE;
			g_WideFullscreenRequested = true; g_WideFullscreenActive = true;
			break;
		case	'w':
		case	'W':
			SysInfo.dx = 0;
			g_DirectDrawInfo.bFullscreen = FALSE;
			g_WideFullscreenRequested = false; g_WideFullscreenActive = false;
			break;
		case	'r':
		case	'R':
			{
				int w = 0, h = 0;
				if (sscanf(lpCmdLine, "%dx%d", &w, &h) == 2 || sscanf(lpCmdLine, "%dX%d", &w, &h) == 2)
				{
					SysInfo.dx = 0;
					g_DirectDrawInfo.bFullscreen = FALSE;
					// Only the current native canvas is accepted; no stale 4:3 preset
					// may select a stretched client size. B3-B7 add their own UX.
					(void)w; (void)h;
					ApplyWindowOuterSize(WINDOW_OUTER_800x600);

					while (*lpCmdLine && *lpCmdLine != ' ' && *lpCmdLine != '\t')
						lpCmdLine++;
				}
			}
			break;
		}
	
		lpCmdLine = EatFrontWhiteChar( lpCmdLine );
	}
}
void SetCurrentWorkingDirectory( void )
{	
	char*	ptr;
	
	GetModuleFileName( g_hInstance, g_szCWD, sizeof( g_szCWD ) );
	ptr = strrchr( g_szCWD, '\\' );
	*ptr = 0;
}

char*
GetCurrentWorkingDirectory( void )
{	
	return	g_szCWD;
}	

void SetInfoFile( void )
{	
	wsprintf( g_szInfoFile, "%s/dragon.ini", g_szCWD );
}	
	
char*
GetInfoFile( void )
{	
	return	g_szInfoFile;
}	
	
char*
EatFrontWhiteChar( char* pStr )
{	
	char*	szWhite = " \t\n\r";
	
    if ( pStr )
    {
		while ( *pStr )
		{
			if ( strchr( szWhite, *pStr ) )
			{
				pStr++;
			}
			else
			{
				break;
			}
		}	
    }
        
    return  pStr;    
}	
	
char*
EatRearWhiteChar( char* pStr )
{	
	char*	szWhite = " \t\n\r";
	char*	pRear;
	
	pRear = pStr + strlen( pStr ) - 1;
	if ( pRear )
	{
		while ( pStr <= pRear )
		{
			if ( strchr( szWhite, *pRear ) )
			{
				*pRear-- = 0;
			}
			else
			{
				break;
			}
		}
	}
	
	return	pStr;
}	
	
BOOL
ShowErrorMessage( char* lpszMessage )
{	
	MessageBox( g_hwndMain, lpszMessage, "Dragon Raja Online", MB_OK );
	return	FALSE;
}	
	
	
	
	

														
///////////////////////////////////////////////////////////////////////////////
// window procedure										
																
void MouseProcess( UINT message, WPARAM wParam, LPARAM lParam)
{	
	int x, y;

	{
		int pmx = (int)LOWORD(lParam);
		int pmy = (int)HIWORD(lParam);
		MapClientToLogic(&pmx, &pmy);
		// Keep the game-drawn cursor following the mouse while the GM panel /
		// map editor consumes the event (otherwise it freezes outside the UI).
		g_pointMouseX = g_pointMouse.x = pmx;
		g_pointMouseY = g_pointMouse.y = pmy;
		// task-125: player-facing mercenary windows exist in every build.
#ifdef GM_DEV_BUILD
		if (GmDevTeleportMouse(message, pmx, pmy)) return;
#endif
		if (GmDevMercMouse(message, pmx, pmy)) return;
#ifdef GM_DEV_BUILD
		if (GmDevPanelMouse(message, pmx, pmy)) return;
		if (GmDevMapMouse(message, pmx, pmy)) return;
#endif
	}

	switch( message )										
	{														
	case WM_LBUTTONUP     :	g_nLButtonState = STATE_BUTTON_RELEASED; LButtonDownIng= 0;	tool_MyHouseLBU( wParam, lParam ); ReleaseCapture();				break;
	case WM_LBUTTONDOWN   :	YouCanHeroActionProc = 1; YouCanViewTipsCheck  = 1;g_nLButtonState = STATE_BUTTON_PRESSED;  LButtonDownIng= 1;	tool_MyHouseLBD( wParam, lParam ); SetCapture( g_hwndMain);		break;
	case WM_RBUTTONUP	  :	g_nRButtonState = STATE_BUTTON_RELEASED; RButtonDownIng= 0;	ReleaseCapture();				break;
	case WM_RBUTTONDOWN   :	g_nRButtonState = STATE_BUTTON_PRESSED;	 RButtonDownIng= 1;	SetCapture( g_hwndMain);  		break;
	case WM_LBUTTONDBLCLK :	g_nLDButtonState = STATE_BUTTON_DOUBLECLICK;	SetCapture( g_hwndMain);		break;
	case WM_RBUTTONDBLCLK :	g_nRDButtonState = STATE_BUTTON_DOUBLECLICK;	SetCapture( g_hwndMain);		break;
	}												
							
	x = LOWORD( lParam );
	y = HIWORD( lParam );
	MapClientToLogic(&x, &y);

#ifdef _DEBUG
	y += ::GetSystemMetrics(SM_CYMENUSIZE);
#endif
	
	if(LButtonDownIng==1 )								
	{															
		g_DragMouse.ex=x+Mapx;	//마우스의 화면좌표에 맵의 절대 좌표를 더함
		g_DragMouse.ey=y+Mapy;	
	}


	AdjustSkillMouseCursor( &x, &y );
		
	
	// 현재 노가다 기술을 하는 중이면   마우스는 그 박스안에 있어야 한다. 
	g_pointMouseY = g_pointMouse.y = y;
	g_pointMouseX = g_pointMouse.x = x;
	Mox =  Mapx + g_pointMouseX;		Moy =  Mapy + g_pointMouseY;
	
	/*int		SkillNo;
int		SkillStatus;
Spr	   *SkillIcon;
int		SkillItemNo;			// 기술에 사용될  Item의 번호.
POS		SkillItemPOS;			// 기술에 사용될  Item의 위치값.



bool	SkillMouseDontMoveFlag;	//	노가다를 해야 하는 기술은 한번 그곳을 선택하면   오른쪽마우스로 취소하든가 NogadaCount가 Max가 될때까지 기다려야 한다. 
DWORD	SkillRetryTime;
int		SkillDontMoveSx,SkillDontMoveSy,SkillDontMoveEx,SkillDontMoveEy;
bool	YouCanNogadaFlag;
*/

}															

//1206 zhh
//#include "Language.h" //010215 lsw 주석처리.


// 10505 KHS  //010605 lms
bool chinese_input;
void CheckChineseInput( HWND hwnd, LPARAM lParam )
{
	const bool bChinese = ((lParam & 0x00ff) == 0x0004);
	chinese_input = bChinese;
	// Windowed clients keep the HWND clipper that InitDirectDraw bound to the
	// primary surface. Releasing it on a non-Chinese IME switch left the
	// primary surface with a dangling clipper; the next windowed Blt hung or
	// crashed. IME switching only updates chinese_input in windowed mode.
	if( !g_DirectDrawInfo.bFullscreen )
		return;
	HRESULT hResult;
	if( bChinese )
	{
		if( g_DirectDrawInfo.lpDirectDrawSurfacePrimary )
			g_DirectDrawInfo.lpDirectDrawSurfacePrimary->SetClipper( NULL );
		if( g_DirectDrawInfo.lpClipper )
		{
			g_DirectDrawInfo.lpClipper->Release();
			g_DirectDrawInfo.lpClipper = NULL;
		}
		hResult = g_DirectDrawInfo.lpDirectDraw->CreateClipper( 0, &g_DirectDrawInfo.lpClipper, NULL );
		if( hResult == DD_OK )
		{
			g_DirectDrawInfo.lpClipper->SetHWnd( 0, g_hwndMain );
			if( g_DirectDrawInfo.lpDirectDrawSurfacePrimary )
				g_DirectDrawInfo.lpDirectDrawSurfacePrimary->SetClipper( g_DirectDrawInfo.lpClipper );
		}
		else
			chinese_input = false;
	}
	else
	{
		// Detach before Release so primary never retains a dangling pointer.
		if( g_DirectDrawInfo.lpDirectDrawSurfacePrimary )
			g_DirectDrawInfo.lpDirectDrawSurfacePrimary->SetClipper( NULL );
		if( g_DirectDrawInfo.lpClipper )
		{
			g_DirectDrawInfo.lpClipper->Release();
			g_DirectDrawInfo.lpClipper = NULL;
		}
	}
}

LRESULT CALLBACK WndProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam)
{
	PAINTSTRUCT ps;
	HDC	hDC;
    MINMAXINFO* pMinMax = NULL;
	
	if (EWndMgr.CheckSysKey( message, wParam ) == 0)
	{	//021001 lsw
		return 0;
	}
	
	switch (message)							
	{
	case WM_INPUTLANGCHANGE:
		{
			CheckChineseInput( hWnd, lParam );
			break;
		}
	case WM_SETCURSOR:
		{
			// FOCUS-FIX: never let the Windows arrow / EDIT I-beam replace the game-rendered hand cursor.
			SetCursor(NULL);
			return TRUE;
		}

	case WM_COMMAND:
		{
#ifdef GM_DEV_BUILD
			// New GM shell handles only its own ID_GM_* commands; the legacy
			// SystemMenuProcess stays compiled as the Release no-op.
			if (GmDevMenuProcess(wParam)) break;
#endif
			SystemMenuProcess ( wParam );	
			break;
		}
	case WM_INITMENU:
		{	//soto 030307
#ifdef GM_DEV_BUILD
			GmDevMenuOnInitMenu((HMENU)wParam);
#else
		#ifdef _DEBUG
			MainMenuSelected(wParam,lParam);
		#endif
#endif
			break;
		}	//soto End.
	case WM_CREATE:
		{
			SetCursor( NULL );
			SetTimer( hWnd, 13, 1000, NULL);
			break;
		}					
	case WM_TIMER:
		{
			if (wParam == 13)
			{
				g_curr_time++;
				g_packet_recv_send_checktime++;
			}

#ifdef GM_DEV_BUILD
			if (wParam == 0x474D) { GmDevOnFocusRestoreTimer(); break; }
#endif
			break;
		}
	#ifdef GM_DEV_BUILD
	case WM_EXITMENULOOP:
		{
			GmDevScheduleFocusRestore();
			break;
		}
	case WM_SETFOCUS:
		{
			if (GmDevFocusLoginEditOnMainFocus()) return 0;
			break;
		}
#endif
	case WM_ACTIVATE:
	case WM_ACTIVATEAPP:
		{
			{ char abuf[160]; sprintf(abuf, "msg=0x%04X wParam=%d active=%d fg=%d focus=%d", message, (int)wParam, (int)g_bIsActive, (int)(GetForegroundWindow()==g_hwndMain), (int)(GetFocus()==g_hwndMain)); WideTrace("WM_ACTIVATE", abuf); }
			// FOCUS-FIX: reset frame timebase on every activation path (APP/ACTIVE/CLICKACTIVE).
			// WA_ACTIVE previously omitted InitTime; a long focus gap then became skipCount=dwTimeGab/60-1.
			if (message == WM_ACTIVATEAPP && wParam) g_FrameMgr.InitTime();
			switch (LOWORD(wParam))
			{
			case WA_CLICKACTIVE:
				{
					g_bIsActive = TRUE;
					g_FrameMgr.InitTime();

					if (g_DirectDrawInfo.lpDirectDraw == NULL)
					{
						if (!InitDirectDraw(g_hwndMain, &g_DirectDrawInfo))
						{
							return 0;
						}

						EraseScreen(&g_DirectDrawInfo, RGB(0,0,0));
					}
					SetCursor(NULL); // FOCUS-FIX: WA_CLICKACTIVE reinit had no cursor hide
					break;
				}
			case WA_INACTIVE:
				{
					g_bIsActive = FALSE;
					g_FrameMgr.InitTime();

					// FOCUS-FIX: keep windowed surfaces/clipper while inactive. Recreating them
					// while WideStartUi is in 800x600 created an 800x600 back buffer (pitch1600)
					// while the CPU canvas is 1280x720 -> every UploadCanvasToBack/FlipScreen failed.
					if (g_DirectDrawInfo.lpDirectDraw != NULL && g_DirectDrawInfo.bFullscreen)
					{
						CleanupDirectDraw(&g_DirectDrawInfo);
					}

					break;
				}
			case WA_ACTIVE:
				{
					g_bIsActive = TRUE;
					// FOCUS-FIX: WA_ACTIVE (Alt-Tab/SetForegroundWindow) must also reset the frame timebase.
					g_FrameMgr.InitTime();

					if (g_DirectDrawInfo.lpDirectDraw == NULL)
					{
						if (!InitDirectDraw(g_hwndMain, &g_DirectDrawInfo))
						{
							return 0;
						}

						EraseScreen(&g_DirectDrawInfo, RGB(0,0,0));
					}
					SetCursor(NULL); // FOCUS-FIX: always hide OS cursor after activation
					break;
				}
			}
			
			SetAcquire(g_bIsActive);
			CheckingAccelator_Sub1();
#ifdef GM_DEV_BUILD
			if (g_bIsActive) GmDevFocusLoginEditOnMainFocus();
#endif
			if (g_bIsActive) SetCursor(NULL);
			break;
		}
	case WM_GETMINMAXINFO:
		{								
			pMinMax = (MINMAXINFO*)lParam;
			BOOL minHasMenu = FALSE;
#ifdef GM_DEV_BUILD
			// The menu bar is part of the non-client area and must be counted
			// here too; otherwise ptMaxTrackSize clamps the window and the
			// client area becomes 1280x700 instead of 1280x720.
			if (SysInfo.enable_menu) minHasMenu = TRUE;
#endif
			RECT bounds = {0, 0, g_WindowOuterW, g_WindowOuterH};
			AdjustWindowRectEx(&bounds,
				WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, minHasMenu, 0);
			pMinMax->ptMinTrackSize.x = bounds.right - bounds.left;
			pMinMax->ptMinTrackSize.y = bounds.bottom - bounds.top;
			pMinMax->ptMaxTrackSize.x = pMinMax->ptMinTrackSize.x;
			pMinMax->ptMaxTrackSize.y = pMinMax->ptMinTrackSize.y;
			break;					
		}								
	case WM_MOVE:							
	case WM_SIZE:						
		{						
			if (g_DirectDrawInfo.bFullscreen)
				SetRect(&g_DirectDrawInfo.rectPrimarySurface, 0, 0,
					GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN));
			else UpdateWindowPresentationRect(hWnd);

			break;										
		}													
	case WM_PAINT:								
		{	
			if (g_bIsActive)
			{
				hDC = BeginPaint(hWnd, &ps);
				EndPaint(hWnd, &ps);
			}

			break;
		}
	case WM_ERASEBKGND:
		return 1;
	case WM_MOUSEWHEEL:
#ifdef GM_DEV_BUILD
		if (GmDevTeleportOnWheel((short)HIWORD(wParam))) return 0;
		if (GmDevMapOnWheel((short)HIWORD(wParam))) return 0;
#endif
		break;
	case WM_SYSKEYDOWN:
		{
#ifdef GM_DEV_BUILD
			// F10 is a system key: real keyboards deliver WM_SYSKEYDOWN.
			if (GmDevTeleportOnKeyDown(wParam, lParam)) return 0;
			if (wParam == VK_F10)
			{
				if (GmDevMapOnKeyDown(wParam, lParam)) return 0;
				if (GmDevPanelOnKeyDown(wParam, lParam)) return 0;
			}
#endif
			break;
		}
	case WM_SYSKEYUP:
#ifdef GM_DEV_BUILD
		if (wParam == VK_F10) return 0;
#endif
		break;
	case WM_KEYDOWN:
		{		
			if( wParam == VK_F11 && ( lParam & (1 << 30) ) == 0 )
			{
				WideDisplay_ToggleFullscreen( hWnd );
				return 0;
			}
#ifdef GM_DEV_BUILD
			if (GmDevTeleportOnKeyDown(wParam, lParam)) return 0;
			if (GmDevMapOnKeyDown(wParam, lParam)) return 0;
#endif
			if (GmDevMercOnKeyDown(wParam, lParam)) return 0;
#ifdef GM_DEV_BUILD
			if (GmDevPanelOnKeyDown(wParam, lParam)) return 0;
#endif
			DoSomeThingWithKey( wParam, lParam );		// tool.cpp
			CheckCharacterFrameOrder( wParam, lParam );	// tool.cpp
			
			switch (wParam)
			{
			case VK_RETURN:		
				{
					if (!IsChatBoxActive())		// 0601 YGI
					{
						SetChatMode(CM_MESSAGE);
					}

					break;
				}
			}

			break;
		}
	case WM_CHAR:
		{
			switch (wParam)
			{
			case VK_RETURN:		
			case VK_TAB:		
				{
					return 0;
				}
			}

			break;
		}
	case WM_KEYUP://021008 lsw
		{
			const int nVirtKey = (int)wParam;	// virtual-key code 
			LPARAM lKeyData = lParam;			// key data
			
			switch (nVirtKey)
			{
			case VK_F1:
			case VK_F2:
			case VK_F3:
			case VK_F4:
			case VK_F5:
			case VK_F6:
			case VK_F7:
			case VK_F8:
				{
					::DoQuickmemoryByKeyInput(nVirtKey,false);
					return 0;
				}
			}

			break;
		}
	case WM_LBUTTONDOWN:
	case WM_LBUTTONUP:
	case WM_RBUTTONDOWN:
	case WM_RBUTTONUP:
	case WM_LBUTTONDBLCLK:
	case WM_RBUTTONDBLCLK:
		{		
			MouseProcess( message, wParam, lParam);
			break;	
		}	
	case WM_MOUSEMOVE:
		{
			MouseProcess( message, wParam, lParam);
			break;	
		}
	case MM_MCINOTIFY:			// MCI 통지 메시지를 받는다.
		{
			if (wParam == MCI_NOTIFY_SUCCESSFUL)    // 연주가 끝났을때.
			{
				PlayBackMusic(g_hwndMain, CurMidi);
			}
			else if (CurMidi >= 0)
			{
				PlayBackMusic(g_hwndMain, CurMidi);
			}
			
			break;
		}
	case WM_DESTROY:
		{	
			PostQuitMessage( 0 );	
			break;					
		}								
	}		
	
	return DefWindowProc( hWnd, message, wParam, lParam );
}

void CALLBACK TimerProc(HWND hWnd, UINT nMsg, UINT nTimerid, DWORD dwTime)
{	//< CSD-CN-031215
	if (nTimerid == g_idSafeTimer)
	{ 	//< PowerZ-030116
		HWND hSafeWnd = g_sysSecurity.GetSafeWindowHandle();
		
		if (!IsWindow(hSafeWnd))
		{ 
			KillTimer(hWnd, g_idSafeTimer);
			PostMessage(hWnd, WM_CLOSE, 0, 0);
		}
	}	//> PowerZ-030116
}	//> CSD-CN-031215

BOOL LoadGameInfo( void )
{
	GetPrivateProfileString( "network", "host1", "", g_GameInfo.proxy_ip[0], sizeof( g_GameInfo.proxy_ip[0] ), g_szInfoFile );
	if ( g_GameInfo.proxy_ip[0][0]== 0 )
	{
		return	FALSE;
	}
	GetPrivateProfileString( "network", "host2", "", g_GameInfo.proxy_ip[1], sizeof( g_GameInfo.proxy_ip[1] ), g_szInfoFile );
	if ( g_GameInfo.proxy_ip[1][0]== 0 )
	{
		return	FALSE;
	}
	g_GameInfo.version = GetPrivateProfileInt( "network", "ver", 0, g_szInfoFile );
	if ( g_GameInfo.version == 0 )
	{
		return	FALSE;
	}
	else
	{
//	char temp[ MAX_PATH];
//	sprintf( temp, "%d", 400 );
//	WritePrivateProfileString( "network", "ver", temp, "dragon.ini" );
	}

	// 010711 YGI
	g_SelectServerIndex = GetPrivateProfileInt( "network", "ServerSet", 0, g_szInfoFile );

	//< kjy-040325 
	// 일스 선택 방지 플래그를 dragon.ini파일로부터 입력받는다. 
	char szKeySelectYilse[50];
	memset( szKeySelectYilse, '\0', 50 );
	sprintf( szKeySelectYilse, "name%d_prevent_select_yilse", g_SelectServerIndex+1 );
	g_GameInfo.preventSelectYilse = GetPrivateProfileInt( "network", szKeySelectYilse, 0, g_szInfoFile );
	//> kjy-040325 


	//< CSD-040127
#ifdef KOREA_LOCALIZING_
	g_GameInfo.proxy_port = GetPrivateProfileInt("network", "proxy_port", 9004, g_szInfoFile);
#else
	g_GameInfo.proxy_port = GetPrivateProfileInt("network", "proxy_port", 9000, g_szInfoFile);
#endif
	g_GameInfo.agent_port = GetPrivateProfileInt("network", "agent_port", 9001, g_szInfoFile);
	if (g_GameInfo.proxy_port <= 0 || g_GameInfo.proxy_port > 65535 ||
		g_GameInfo.agent_port <= 0 || g_GameInfo.agent_port > 65535) return FALSE;
	if (GetPrivateProfileInt("network", "direct_agent", 0, g_szInfoFile))
	{
		SysInfo.enteragent = 1;
		strcpy(SysInfo.agentip, g_GameInfo.proxy_ip[0]);
	}
	//> CSD-040127
	return	TRUE;
}	
	
int LoadingGameData()
{	// eLoadingGameDataStep 를 사용
	static int s_iLoadingPos = LGDS_FIRST;
	
	switch (s_iLoadingPos)
	{
	case LGDS_FIRST:
		{
			LoadAttackRangeTable(0);
			LoadAttackRangeTable(1);

			if (SysInfo.notconectserver)
			{
				s_iLoadingPos = LGDS_STEP1;
				return s_iLoadingPos;
			}

			DWORD StartTime = ::timeGetTime();
			ListenCommand = CMD_NONE;
			
			while (true)
			{	
				DWORD Duration = ::timeGetTime( ) - StartTime;
				
				if (Duration > WAIT_TIME_RESPONSE_DURATION) // 030930 kyo
				{
					s_iLoadingPos = LGDS_FIRST;
					return -1;								
				}
				
				if (HandleRunning(&connections) <= 0)
				{																	
					Release(&connections);
					s_iLoadingPos = LGDS_FIRST;
					return -2;											
				}																		
				
				if (ListenCommand == CONNECT_REFUSE)
				{
					s_iLoadingPos = LGDS_FIRST;
					return -3;
				}
				
				if (ListenCommand == CMD_CONNECT_INFO)
				{
					s_iLoadingPos = LGDS_STEP1;	
					return s_iLoadingPos;
				}
			}

			break;
		}
	case LGDS_STEP1:
		{
			HandleRunning(&connections);
			g_Volume_Off = 1; // 로딩이 끝날 때까지 배경음악 이외의 소리 안나오게
			
			if (SysInfo.notconectserver)
			{
				if (!BuildCharacterList(&g_CharacterList))
				{
					JustMsg(lan->OutputMessage(6, 8)); //010215 lsw
				}
			}

			s_iLoadingPos = LGDS_STEP2;
			break;
		}
	case LGDS_STEP2:
		{
			MapBuild(&g_Map, MapName);	// map
			
			if (HandleRunning(&connections) <= 0)
			{
				Release(&connections);
				return -2;
			}

			s_iLoadingPos = LGDS_STEP3;
			break;
		}
	case LGDS_STEP3 :
		{
			LoadTOI(MapName);
			HandleRunning(&connections );
			BuildRoofHeader(&g_RoofHeader, MapName);					// rof
			HandleRunning(&connections);
			BuildEventList(MapName);									// ent
			HandleRunning(&connections);
			
			ReqTacSkillExp();	// 전체 택틱 수치 가져오기
			HandleRunning(&connections);
			AllReqSkillExp();	// 전체 스킬 경험치 가져오기
			HandleRunning(&connections);
			s_iLoadingPos = LGDS_STEP4;
			break;
		}
	case LGDS_STEP4:		
		{
			LoadMapSource2( MapName );									// sou		
			HandleRunning( &connections);
			s_iLoadingPos = LGDS_STEP5;
			break;
		}
	case LGDS_STEP5: 
		{
			LoadCharSpriteData( "./char/000000.spr",  &CharBuf[0],  &CharBufLength[0], &CharSpr[0], LD_CHAR_SPRITE_ALL_LOAD);
			HandleRunning(&connections);
			s_iLoadingPos= LGDS_STEP6;
			break;
		}
	case LGDS_STEP6: 
		{
			LoadCharSpriteData( "./char/001000.spr",  &CharBuf[1],  &CharBufLength[1], &CharSpr[1], LD_CHAR_SPRITE_ALL_LOAD);
			LoadHeroClothAccessoryData( 104, 107 );
			
			char tempfilename[FILENAME_MAX];
			const int preloadcharsprite[21] = {29,30,37,38,46,72,79,1005,1006,1017,1018,1019,1020,1027,1028,1041,1060,1061,1075,1083,1092 };
						
			for (int i = 0; i < 21; ++i)
			{
				int tt = preloadcharsprite[i];
				sprintf(tempfilename, "./char/%06d.spr", tt);
				LoadCharSpriteData(tempfilename, &CharAccessoryBuf[tt/1000][tt%1000], &CharAccessoryBufLength[ tt/1000][tt%1000], &CharAccessorySpr[tt/1000][tt%1000], LD_CHAR_SPRITE_ALL_LOAD);
				HandleRunning(&connections);
			}
			
			HandleRunning(&connections);
			s_iLoadingPos = LGDS_STEP7;	
			break;
		}
	case LGDS_STEP7:
		{
			LoadClothOrderData();	
			HandleRunning(&connections);
			s_iLoadingPos = LGDS_STEP8;
			break;
		}
	case LGDS_STEP8 : 
		{
			LoadBrightData();			
			HandleRunning(&connections);
			s_iLoadingPos = LGDS_STEP9;
			break;
		}
	case LGDS_STEP9: 	
		{
			StartSetView(Hero);
			HandleRunning(&connections);
			s_iLoadingPos = LGDS_STEP10;
			break;
		}
	case LGDS_STEP10: 
		{
			LoadMenuData(1);
			HandleRunning(&connections);
			s_iLoadingPos = LGDS_STEP11;
			break;
		}
	case LGDS_STEP11: 
		{
			LoadMenuData(2);
			HandleRunning(&connections);
			s_iLoadingPos = LGDS_STEP12;
			break;
		}
	case LGDS_STEP12:
		{
			LoadHongSkillTable();
			HandleRunning(&connections);
			LoadMenuData(5);
			HandleRunning(&connections);

			if (CurOpenHouse >= 0)
			{
				RecvRoofOpen(CurOpenHouse);
			}

			InitHpUpDown();
			HandleRunning(&connections);
			s_iLoadingPos = LGDS_FIRST;
			return LGDS_END; // 이것만 예외 처리
		}
	}
	
	return s_iLoadingPos;
}
