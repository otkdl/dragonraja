#include "..\stdafx.h"
#include "..\LowerLayers\packed.h"
#include "..\LowerLayers\servertable.h"
#include "..\LowerLayers\mylog.h"
#include "CItem.h"
#include "Chatting.h"
#include "UserManager.h"
#include "BattleManager.h"
#include "MercenaryManager.h"

// M2.2: independent GM self-visibility state (AdminControl.cpp).
extern bool GmDevSelfIsHidden(int cn);

extern void	SendCharacterCondition( CHARLIST*, int);
extern void UserAddBasicData(  t_connection c[], int from, int to, t_server_user_add *p );

SORT_DATA PC_TABLE[DRAGON_MAX_CONNECTIONS_ + 1];
SORT_DATA NPC_TABLE[MAX_NPC_LIST];
SORT_DATA ITEM_TABLE[MAX_ITEM_LIST];
CMD_AREA CMD_AREA_TABLE[MAX_CMD_AREA];

int PC_COUNT = 0;
int NPC_COUNT = 0;
int ITEM_COUNT = 0;
int CMD_AREA_COUNT = 0;

// Per-owner high-water marks for the 8192-slot area tables.  Only live
// entries (and trailing holes) are scanned; all slot changes use the
// checked helpers in WideAreaPolicy.h so these marks stay authoritative.
static int g_connectionAreaHigh[DRAGON_MAX_CONNECTIONS_ + 1] = {};
static int g_npcAreaHigh[MAX_NPC_LIST] = {};
int GetConnectionAreaHighWater(int cn) { return g_connectionAreaHigh[cn]; }
static int NpcAreaHigh(int npc) { return g_npcAreaHigh[npc]; }

// 2000/11/09, chan78 :: New CastMe2Other()
void CastMe2Other(int cn, t_packet *packet)
{
	// M2.2: a hidden GM sends no area broadcasts (moves/actions/chat).
	if (GmDevSelfIsHidden(cn)) return;
	t_packet* a = packet;
	
	if (connections[cn].dwAgentConnectionIndex)
	{
		for (int i = 0; i < GetConnectionAreaHighWater(cn); ++i)
		{
			if (connections[cn].area_tbl[i].bAlive == TRUE)
			{
				if (connections[cn].area_tbl[i].Type == 1)
				{
					if (connections[connections[cn].area_tbl[i].ID].dwAgentConnectionIndex)
					{
						DWORD dwTargetAgentConnectionIndex = connections[connections[cn].area_tbl[i].ID].dwAgentConnectionIndex;
						DWORD dwTargetID = connections[connections[cn].area_tbl[i].ID].dwIDForAgent;
						
						if (g_pServerTable->GetPackedMsg( dwTargetAgentConnectionIndex))
						{
							if (g_pServerTable->GetPackedMsg(dwTargetAgentConnectionIndex)->GetUserNum() == 0)
							{
								g_pServerTable->GetPackedMsg(dwTargetAgentConnectionIndex)->SetMsg((char*)packet, sizeof(t_header) + packet->h.header.size);
							}

							g_pServerTable->GetPackedMsg(dwTargetAgentConnectionIndex)->AddUser(dwTargetID);
						} 
						else 
						{
							MyLog(LOG_FATAL, "Oops!!!(CI:%d, CN:%d)'s ->GetPackedMsg() is NULL", dwTargetAgentConnectionIndex, dwTargetID);
						}
					}
				}
			}		
		}
	}
	
	g_pServerTable->SendPackedMsg();
	return;
}


void CastNPC2Other(int npc, t_packet *packet)
{	// NPC를 가지고 있는 모든 PC에게 뿌려준다. 
	 for (int i = 0; i < PC_COUNT; ++i)
	 {
		for (int j = 0; j < GetConnectionAreaHighWater(PC_TABLE[i].ID); ++j)
		{
			if (connections[PC_TABLE[i].ID].area_tbl[j].bAlive == TRUE)
			{
				if (connections[PC_TABLE[i].ID].area_tbl[j].Type == 2 && connections[PC_TABLE[i].ID].area_tbl[j].ID == npc && connections[PC_TABLE[i].ID].dwAgentConnectionIndex) 
				{
					if (g_pServerTable->GetPackedMsg(connections[PC_TABLE[i].ID].dwAgentConnectionIndex)) 
					{
						if (g_pServerTable->GetPackedMsg(connections[PC_TABLE[i].ID].dwAgentConnectionIndex)->GetUserNum() == 0) 
						{
							g_pServerTable->GetPackedMsg(connections[PC_TABLE[i].ID].dwAgentConnectionIndex)->SetMsg((char*)packet, sizeof(t_header) + packet->h.header.size);
						}

						g_pServerTable->GetPackedMsg(connections[PC_TABLE[i].ID].dwAgentConnectionIndex)->AddUser(connections[PC_TABLE[i].ID].dwIDForAgent);
					} 
					else 
					{
						MyLog(LOG_FATAL, "Oops!!!(CI:%d, CN:%d)'s ->GetPackedMsg() is NULL", PC_TABLE[i].ID, connections[PC_TABLE[i].ID].dwAgentConnectionIndex);
					}
				}
			}
		}
	 }

	g_pServerTable->SendPackedMsg();
	return;
}
// Modified by chan78 at 2000/11/09
void SendModifyPositionNPC( t_connection c[], int ch )
{
	t_packet packet;
	packet.h.header.type = CMD_MODIFY_POSITION;
	packet.h.header.size = sizeof( t_server_modify_position );
	packet.u.server_modify_position.server_id = ch + 10000;
	packet.u.server_modify_position.gox	= NPCList[ch].MoveGox;
	packet.u.server_modify_position.goy	= NPCList[ch].MoveGoy;

	for (int i = 0; i < PC_COUNT; ++i)
	{
		for (int j = 0; j < GetConnectionAreaHighWater(PC_TABLE[i].ID); ++j)
		{
			if (c[PC_TABLE[i].ID].area_tbl[j].bAlive == TRUE)
			{
				if (c[PC_TABLE[i].ID].area_tbl[j].Type == 2 && c[PC_TABLE[i].ID].area_tbl[j].ID == ch && c[PC_TABLE[i].ID].dwAgentConnectionIndex != 0)
				{
					if (g_pServerTable->GetPackedMsg(c[PC_TABLE[i].ID].dwAgentConnectionIndex)) 
					{
						if (g_pServerTable->GetPackedMsg(c[PC_TABLE[i].ID].dwAgentConnectionIndex)->GetUserNum() == 0) 
						{
							g_pServerTable->GetPackedMsg(c[PC_TABLE[i].ID].dwAgentConnectionIndex)->SetMsg( (char*)&packet, (sizeof(t_header)+packet.h.header.size));
						}

						g_pServerTable->GetPackedMsg(c[PC_TABLE[i].ID].dwAgentConnectionIndex)->AddUser(c[PC_TABLE[i].ID].dwIDForAgent);
					} 
					else 
					{
						MyLog(LOG_FATAL, "Oops!!!(CI:%d, CN:%d)'s ->GetPackedMsg() is NULL", PC_TABLE[i].ID, connections[PC_TABLE[i].ID].dwAgentConnectionIndex);
					}
				}
			}
		}
	}

	g_pServerTable->SendPackedMsg();
}
// Modified by chan78 at 2000/11/09
void RecvNPCModifyPos( int cn, int id, int mx, int my )
{	
	id -= 10000;

	if (id < NPC_LIST_START || id >= MAX_NPC_LIST)
	{	
		return;
	}	

	if (!connections[cn].dwAgentConnectionIndex || connections[cn].state < CONNECT_JOIN)
	{
		return;
	}

	if (NPCList[id].ctrlpc != cn)
	{
		return;
	}
	
	NPCList[id].MoveGox = NPCList[id].MoveSx = mx;
	NPCList[id].MoveGoy = NPCList[id].MoveSy = my;
	NPCList[id].MoveGox = mx*TILE_SIZE;
	NPCList[id].MoveGoy = my*TILE_SIZE;
	NPCList[id].MoveLength = NPCList[id].MovePathCount=  0;
	SetArea(MOVE_NPC_AREA, id);
	return;// 0906 KHS
	
	t_packet packet;
	packet.h.header.type = CMD_MODIFY_POSITION;
	packet.h.header.size = sizeof(t_server_modify_position);
	packet.u.server_modify_position.server_id = id + 10000;
	packet.u.server_modify_position.gox	= NPCList[id].MoveGox;
	packet.u.server_modify_position.goy	= NPCList[id].MoveGoy;
		
	for (int i = 0; i < PC_COUNT; ++i)
	{	
		for (int j = 0; j < GetConnectionAreaHighWater(PC_TABLE[i].ID); ++j)
		{
			if (connections[PC_TABLE[i].ID].area_tbl[j].bAlive == TRUE)
			{
				if (connections[PC_TABLE[i].ID].area_tbl[j].Type == 2 && connections[PC_TABLE[i].ID].area_tbl[j].ID == id && connections[PC_TABLE[i].ID].dwAgentConnectionIndex)
				{
					if (g_pServerTable->GetPackedMsg(connections[PC_TABLE[i].ID].dwAgentConnectionIndex)) 
					{
						if (g_pServerTable->GetPackedMsg(connections[PC_TABLE[i].ID].dwAgentConnectionIndex)->GetUserNum() == 0) 
						{
							g_pServerTable->GetPackedMsg(connections[PC_TABLE[i].ID].dwAgentConnectionIndex)->SetMsg( (char*)&packet, (sizeof(t_header)+packet.h.header.size));
						}

						g_pServerTable->GetPackedMsg(connections[PC_TABLE[i].ID].dwAgentConnectionIndex)->AddUser(connections[PC_TABLE[i].ID].dwIDForAgent);
					} 
					else 
					{
						MyLog(LOG_FATAL, "Oops!!!(CI:%d, CN:%d)'s ->GetPackedMsg() is NULL", PC_TABLE[i].ID, connections[PC_TABLE[i].ID].dwAgentConnectionIndex);
					}
				}
			}
		}
	}

	g_pServerTable->SendPackedMsg();
}
	
// Modified by chan78 at 2000/11/09
void SendMoveNPCArea(t_connection c[], int npc )
{
	t_packet packet;
	int i, j;

	if( PC_COUNT <= 0 )  return;

	packet.h.header.type = CMD_MOVE;
	if( SettingMoveData_( npc+10000, &NPCList[npc], &packet ) == 0 ) return;

	for(i = 0; i < PC_COUNT; i ++)
	{
		for(j = 0; j < GetConnectionAreaHighWater(PC_TABLE[i].ID); j ++)
		{
			if(c[PC_TABLE[i].ID].area_tbl[j].bAlive == TRUE)
			{
				if(c[PC_TABLE[i].ID].area_tbl[j].Type == 2 && c[PC_TABLE[i].ID].area_tbl[j].ID == npc && c[PC_TABLE[i].ID].dwAgentConnectionIndex)
				{
					if( g_pServerTable->GetPackedMsg( c[PC_TABLE[i].ID].dwAgentConnectionIndex ) ) 
					{
						if( g_pServerTable->GetPackedMsg( c[PC_TABLE[i].ID].dwAgentConnectionIndex )->GetUserNum() == 0 ) 
						{
							g_pServerTable->GetPackedMsg( c[PC_TABLE[i].ID].dwAgentConnectionIndex )->SetMsg( (char*)&packet, (sizeof(t_header)+packet.h.header.size) );
						}
						g_pServerTable->GetPackedMsg( c[PC_TABLE[i].ID].dwAgentConnectionIndex )->AddUser( c[PC_TABLE[i].ID].dwIDForAgent );
					} 
					else 
					{	//010815 lsw 메세지 조금 수정
						MyLog( LOG_FATAL, "SendMoveNPCArea Failed.(CI:%d, CN:%d)'s ->GetPackedMsg() is NULL Agent has problem", PC_TABLE[i].ID, connections[PC_TABLE[i].ID].dwAgentConnectionIndex );
					}
				}
			}
		}
	}
	g_pServerTable->SendPackedMsg();
};

void SendAttackNPCArea( t_connection c[], int npc )
{
	g_pBattleManager->SendNpcAttack(npc);
}

// Modified by chan78 at 2000/11/09
void JustMessage( char *txt, ... )
{
	return;

	char Str[TEXT_LENGTH];
	memset(Str, 0, TEXT_LENGTH);
	va_list val;
	va_start(val, txt);
	vsprintf(Str, txt, val);
	va_end(val);

	int length = strlen( Str );
	if(length <= 0 || length >= TEXT_LENGTH) return;
	
	t_packet packet;
	packet.h.header.size = sizeof(t_server_chat_data)-TEXT_LENGTH+length;
	packet.h.header.type = CMD_CHAT_DATA;
	packet.u.server_chat_data.length = (unsigned char)length;
	packet.u.server_chat_data.type = (unsigned char)CHATTYPE_NORMAL;
	memset(packet.u.server_chat_data.text, 0, TEXT_LENGTH);
	memcpy(packet.u.server_chat_data.text, Str, length);

	for (int i = DRAGON_CONNECTIONS_START; i < DRAGON_MAX_CONNECTIONS; ++i)
	{
		if(connections[i].dwAgentConnectionIndex && connections[i].state >= CONNECT_JOIN)
		{
			packet.u.server_chat_data.server_id = i;
			
			if( g_pServerTable->GetPackedMsg( connections[i].dwAgentConnectionIndex ) ) 
			{
				if( g_pServerTable->GetPackedMsg( connections[i].dwAgentConnectionIndex )->GetUserNum() == 0 ) 
				{
					g_pServerTable->GetPackedMsg( connections[i].dwAgentConnectionIndex )->SetMsg( (char*)&packet, (sizeof(t_header)+packet.h.header.size) );
				}

				g_pServerTable->GetPackedMsg( connections[i].dwAgentConnectionIndex )->AddUser( connections[i].dwIDForAgent );
			} 
			else 
			{
				MyLog( LOG_FATAL, "Oops!!!(CI:%d, CN:%d)'s ->GetPackedMsg() is NULL", PC_TABLE[i].ID, connections[PC_TABLE[i].ID].dwAgentConnectionIndex );
			}
		}
	}

	g_pServerTable->SendPackedMsg();
}

void SendNPCChatArea( int npc, char *String, ...  )
{
	va_list val;
	char Str[ TEXT_LENGTH];	
	t_packet packet;		
									
	if( String == NULL ) return;
							
	va_start( val, String );
	vsprintf( Str, String, val );
	va_end( val );			
							
	int length = strlen( Str );
	if( length == 0 ) return;
							
	packet.h.header.type = CMD_CHAT_DATA;
	{						
		packet.u.server_chat_data.server_id = npc+10000;
		packet.u.server_chat_data.type		= (unsigned char)CHATTYPE_NORMAL;
		packet.u.server_chat_data.length	= (unsigned char)length;
		memcpy(packet.u.server_chat_data.text, Str, length);
	}						
	packet.h.header.size = sizeof(t_server_chat_data)-TEXT_LENGTH+length;


							
	CastNPC2Other( npc, &packet );	
}

// Modified by chan78 at 2000/11/09
void SendChatArea(const int cn, t_packet *packet)
{
	const int type		= (int)packet->u.client_chat_data.type;
	packet->u.client_chat_data.text[TEXT_LENGTH-1] = 0;//혹시나 하는 상황 때문에 마지막을 널문자로 채운다
	const int iLen = ::strlen(packet->u.client_chat_data.text);

	if(iLen <= 0 || iLen >= TEXT_LENGTH)
	{
		return;
	}
	
	packet->h.header.type					= CMD_CHAT_DATA;
	packet->h.header.size = sizeof(t_server_chat_data)-TEXT_LENGTH+iLen+1;

	packet->u.server_chat_data.server_id	= cn;
	packet->u.server_chat_data.type			= type;
	packet->u.server_chat_data.length		= iLen;///다행히 위에서 255로 막는다

	t_connection *pConnect = &connections[cn];
	for( int i = 0; i < GetConnectionAreaHighWater(cn); i++ )
	{
		if( TRUE != pConnect->area_tbl[i].bAlive){continue;}
		if( pConnect->area_tbl[i].Type == 1
		&&	pConnect->dwAgentConnectionIndex) 
		{
			const DWORD dwTargetAgentConnectionIndex = connections[pConnect->area_tbl[i].ID].dwAgentConnectionIndex;
			const DWORD dwTargetID = connections[pConnect->area_tbl[i].ID].dwIDForAgent;
			// Modified by chan78 at 2000/12/13 :: 패치됨...
			if( g_pServerTable->GetPackedMsg( dwTargetAgentConnectionIndex ) )
			{
				if( g_pServerTable->GetPackedMsg( dwTargetAgentConnectionIndex )->GetUserNum() == 0 ) 
				{
					g_pServerTable->GetPackedMsg( dwTargetAgentConnectionIndex )->SetMsg( (char*)packet, (sizeof(t_header)+packet->h.header.size) );
				}
				g_pServerTable->GetPackedMsg( dwTargetAgentConnectionIndex )->AddUser( dwTargetID );
			} 
			else 
			{
//					MyLog( LOG_FATAL, "Oops!!!(CI:%d, CN:%d)'s ->GetPackedMsg() is NULL", PC_TABLE[i].ID, connections[PC_TABLE[i].ID].dwAgentConnectionIndex );
				MyLog( LOG_FATAL, "Oops!!!(CI:%d, CN:%d)'s ->GetPackedMsg() is NULL", dwTargetAgentConnectionIndex, dwTargetID );
			}
		}
	}
	g_pServerTable->SendPackedMsg();
}
	
extern int g_AI_Select;	// LTS AI

void RemoveNPCControlData(int cn,int NPC_ID)	// LTS NPC BUG
{
	for (int i = 0; i < MAX_PC_CONTROL_NPC; ++i)
	{
		if (connections[cn].chrlst.ctrlnpc[i] == NPC_ID)
		{
			connections[cn].chrlst.ctrlnpc[i] = -1;
			NPCList[NPC_ID].ctrlpc = -1; //문제가 생길지 모른다.
			return;
		}
	}
}

void AddNPCControlData(int cn,int NPC_ID)		// LTS NPC BUG
{
	
}

void CheckNPCControlData(int cn,int NPC_ID)	// LTS NPC BUG	// 2번째 인자 방금 죽은 NPC
{
	for (int i = 0; i < NPC_COUNT; ++i)
	{	// 내영역에 AI할당 못받은놈들...을 재할당 
		if (NPC_TABLE[i].X >= connections[cn].chrlst.X-ADD_AREA_X && 
			NPC_TABLE[i].X <= connections[cn].chrlst.X+ADD_AREA_X && 
			NPC_TABLE[i].Y >= connections[cn].chrlst.Y-ADD_AREA_Y && 
			NPC_TABLE[i].Y <= connections[cn].chrlst.Y+ADD_AREA_Y)
		{	
			if (!NPCList[NPC_TABLE[i].ID].IsDead())
			{
				if (NPCList[NPC_TABLE[i].ID].ctrlpc == -1)
				{
					AddNPCControlData(cn,NPC_TABLE[i].ID);
				}
			}
		}
	}
	
}

extern void CheckDungeonObject( int id, short int cn );	// 020620 YGI 

int SendAddArea(t_connection c[], int cn, int type, int id)
{	
	t_packet packet;
	
	if (type == 1)
	{
		// M2.2 defensive filter: never add a hidden GM to another player.
		if (id != cn && GmDevSelfIsHidden(id)) return 0;
		if (c[id].chrlst.bAlive == REMOVE_)
		{
			return 0;
		}

		packet.h.header.type = CMD_USER_ADD;
		packet.h.header.size = sizeof(t_server_user_add);
		UserAddBasicData(c, id, cn, &packet.u.server_user_add); // NPC_Pattern.cpp
		QueuePacket(c, cn, &packet, 1);
		
		if (c[id].chrlst.MovePathCount) // 현재 이동하고 있는 중이면....
		{
			if (SettingMoveData_(id, &c[id].chrlst, &packet))
			{
				packet.h.header.type = CMD_MOVE;
				QueuePacket(c, cn, &packet, 1);
			}
		}
	}	
	else if (type == 2)
	{	
		if (NPCList[id].bAlive == REMOVE_) 
		{
			return 0;
		}
		
		packet.h.header.type = CMD_NPC_ADD;
		packet.h.header.size = sizeof(t_server_npc_add);
		NPCAddBasicData(id, &packet.u.server_npc_add);
		QueuePacket(c, cn, &packet, 1);
		if (MercenaryIsEntity(&NPCList[id]) || MercenaryIsBarNpc(&NPCList[id]) || MercenaryIsHospitalNpc(&NPCList[id])) MercenaryOnEntityAdded(cn, id);
		
		if (NPCList[id].patterntype == NPC_PATTERN_TAME_)
		{
			SendHostName(cn, &NPCList[id]);
		}
		
		if (NPCList[id].MovePathCount) // 현재 이동하고 있는 중이면....	// LTS NPC BUG
		{
			if (SettingMoveData_(id + 10000, &NPCList[id], &packet))
			{
				packet.h.header.type = CMD_MOVE;
				QueuePacket(c, cn, &packet, 1);
			}
		}

		if (NPCList[id].patterntype != NPC_PATTERN_NO_MOVE_)
		{
			if (NPCList[id].ctrlpc == -1)
			{
				if (!NPCList[id].ChairNum)				// LTS AI2   // 서버 담당 AI이면 컨트롤 할 필요가 없다.
				{
					
					for (int i = 0 ; i < MAX_PC_CONTROL_NPC; ++i)
					{
						if (c[cn].chrlst.ctrlnpc[i] == -1)
						{
							SendNPCControlData(cn, id);
							c[cn].chrlst.ctrlnpc[i]	= id;
							NPCList[ id].ctrlpc	= cn;
							break;
						}
					}	
				}
			}
		}
	}
	else if (type == 3)
	{	
		if (ItemList[ id].bAlive == 0) 
		{
			return 0;
		}
		//이 아래가 다 바뀌었습니다... this lsw 
		t_server_item_add* pi = &packet.u.server_item_add;
		pi->item_id			= id;
		pi->item.item_no	= ItemList[id].item_no;
		pi->item.attr[0]	= ItemList[id].attr[0];
		pi->item.attr[1]	= ItemList[id].attr[1];
		pi->item.attr[2]	= ItemList[id].attr[2];
		pi->item.attr[3]	= ItemList[id].attr[3];
		pi->item.attr[4]	= ItemList[id].attr[4];
		pi->item.attr[5]	= ItemList[id].attr[5];
		pi->offx			= ItemList[id].offx;
		pi->offy			= ItemList[id].offy;
		pi->x				= ItemList[id].x;
		pi->y				= ItemList[id].y;
		// 020620 YGI 
		CheckDungeonObject(id,cn);
		BYTE itempack[50];
		int iZipSize= Zip((BYTE*)pi, sizeof(t_server_item_add), itempack, 100);
		t_server_item_add_ziped* pii = &packet.u.server_item_add_ziped;
		pii->zipedpack[0] = iZipSize;
		
		packet.h.header.type = CMD_ITEM_ADD_ZIPED;		//압축된 아이템 패킷
		packet.h.header.size = iZipSize + 1;
		memcpy(pii->zipedpack,itempack,iZipSize);
		QueuePacket(c, cn, &packet, 1);
	}
	
	return 1;
}

int Zip( BYTE *pbIn, int iSize, BYTE *pbOut, int iMax)
{	// this lsw 패킷 압축(?) 함수 //클라이언트에는 unzip 함수 필요
	int iStatusSize = (iSize - 1)/8 + 1;
	pbOut[0] = iStatusSize;
	BYTE cFlag = 0x01;

	int iStatusPos = 1;				// output buf의 flag index
	int iOutPos = iStatusSize + 1;	// output buf의 index
	memset(&pbOut[1], 0, iStatusSize);

	for (int i = 0; i < iSize; ++i)
	{
		if (pbIn[i])
		{
			pbOut[iStatusPos] |= cFlag;
			pbOut[iOutPos++] = pbIn[i];
		}

		cFlag = cFlag << 1;

		if (!cFlag)
		{
			cFlag = 0x01;
			++iStatusPos;
		}
	}

	return iOutPos;
}

int SendRemoveArea(t_connection c[], int cn, int type, int id)
{
	switch (type)
	{
	case 1:
		{
			t_packet packet;
			packet.h.header.type = CMD_USER_REMOVE;
			packet.h.header.size = sizeof(t_server_user_remove);
			packet.u.server_user_remove.server_id = id;
			QueuePacket(c, cn, &packet, 1);
			break;
		}
	case 2:
		{
			t_packet packet;
			packet.h.header.type = CMD_NPC_REMOVE;
			packet.h.header.size = sizeof(t_server_npc_remove);
			packet.u.server_npc_remove.server_id = id + 10000;
			QueuePacket(c, cn, &packet, 1);
			
			if (NPCList[id].ctrlpc == cn)
			{
				NPCList[id].ctrlpc = -1;
				
				for (int i = 0 ; i < MAX_PC_CONTROL_NPC ; ++i)
				{
					if (c[cn].chrlst.ctrlnpc[i] == id)
					{
						c[cn].chrlst.ctrlnpc[i] = -1;
					}
				}
			}

			break;
		}
	case 3:
		{
			t_packet packet;
			packet.h.header.type = CMD_ITEM_REMOVE;
			packet.h.header.size = sizeof(t_server_item_remove);
			packet.u.server_item_remove.item_id	= id;
			QueuePacket(c, cn, &packet, 1);
			break;
		}
	}

	return 1;
}

// Called after the whole t_connection is zeroed (or as its area-only reset).
// Keeps the separate high-water metadata in lockstep with area_tbl on
// disconnect and before the connection slot is reused by GetNewCN/ACCESSJOIN.
void ResetConnectionAreaState(int cn)
{
	if (cn < 0 || cn > DRAGON_MAX_CONNECTIONS_) return;
	memset(connections[cn].area_tbl, 0, sizeof(connections[cn].area_tbl));
	g_connectionAreaHigh[cn] = 0;
}

int GetAreaTableCount(t_connection c[], int cn, int type)
{
	return type == 0
		? DragonWideArea::FindFirstFreeAreaSlot(c[cn].area_tbl, MAX_AREA_BUFFER, g_connectionAreaHigh[cn])
		: DragonWideArea::FindFirstFreeAreaSlot(NPCList[cn].area_tbl, MAX_AREA_BUFFER, g_npcAreaHigh[cn]);
}

static int EraseNpcAreaEntry(int npcId, int type, int id)
{
	int removed = 0;
	for (;;)
	{
		const int slot = DragonWideArea::FindAreaEntryIndex(
			NPCList[npcId].area_tbl, g_npcAreaHigh[npcId], type, id);
		if (slot < 0) break;
		DragonWideArea::ClearAreaSlot(NPCList[npcId].area_tbl, g_npcAreaHigh[npcId], slot);
		++removed;
	}
	return removed;
}

static int EraseConnectionAreaEntry(t_connection c[], int owner, int type, int id, bool notify)
{
	int removed = 0;
	for (;;)
	{
		const int slot = DragonWideArea::FindAreaEntryIndex(
			c[owner].area_tbl, g_connectionAreaHigh[owner], type, id);
		if (slot < 0) break;
		DragonWideArea::ClearAreaSlot(c[owner].area_tbl, g_connectionAreaHigh[owner], slot);
		++removed;
		if (notify) SendRemoveArea(c, owner, type, id);
	}
	return removed;
}

static void ClearAllNpcAreaEntries(int npcId)
{
	memset(NPCList[npcId].area_tbl, 0, sizeof(NPCList[npcId].area_tbl));
	g_npcAreaHigh[npcId] = 0;
}

int AddAreaNPCTable(t_connection c[], int cn, int type, int id)
{
	for (int i = 0; i < g_npcAreaHigh[id]; ++i)
	{
		if (NPCList[id].area_tbl[i].bAlive == TRUE &&
			NPCList[id].area_tbl[i].Type == 1 && NPCList[id].area_tbl[i].ID == cn)
			return 0;
	}

	const int cnt = GetAreaTableCount(c, id, 1);
	if (cnt < 0) return -1;

	NPCList[id].area_tbl[cnt].Type = 1;
	NPCList[id].area_tbl[cnt].ID = cn;
	NPCList[id].area_tbl[cnt].bAlive = TRUE;
	DragonWideArea::MarkAreaSlotAlive(NPCList[id].area_tbl, g_npcAreaHigh[id], cnt);
	return 1;
}

int AddAreaTable(t_connection c[], int cn, int type, int id)
{
	if (type == 2) // NPC
	{
		const int reverse = AddAreaNPCTable(c, cn, type, id);
		if (reverse < 0)
		{
			MyLog(LOG_FATAL, "AREA table full: owner=%d kind=NPC-reverse capacity=%d", id, MAX_AREA_BUFFER);
			return -1;
		}
	}

	if (DragonWideArea::FindAreaEntryIndex(c[cn].area_tbl,
		g_connectionAreaHigh[cn], type, id) >= 0)
		return 0;

	const int cnt = GetAreaTableCount(c, cn, 0);
	if (cnt < 0)
	{
		// A failed pair must not keep the reverse half.  This also cleans up
		// a pre-existing half left by an older build before retrying.
		if (type == 2) EraseNpcAreaEntry(id, 1, cn);
		MyLog(LOG_FATAL, "AREA table full: owner=%d type=%d capacity=%d (relationship rolled back)", cn, type, MAX_AREA_BUFFER);
		return -1;
	}

	c[cn].area_tbl[cnt].Type = type;
	c[cn].area_tbl[cnt].ID = id;
	c[cn].area_tbl[cnt].bAlive = TRUE;
	DragonWideArea::MarkAreaSlotAlive(c[cn].area_tbl, g_connectionAreaHigh[cn], cnt);
	SendAddArea(c, cn, type, id);
	return 1;
}

// Player visibility is a symmetric pair.  Preflight both tables before adding
// either edge; roll back a newly sent edge if the opposite add still fails.
static int EnsurePlayerAreaPair(t_connection c[], int cn, int other)
{
	// M2.2: while either side is gm_hidden no PC<->PC area edge may exist.
	// GmDevAreaSetHidden() removed existing edges; the same gate prevents
	// movement/area ticks from re-adding them until visibility is restored.
	if (GmDevSelfIsHidden(cn) || GmDevSelfIsHidden(other)) return 1;
	const int forward = DragonWideArea::FindAreaEntryIndex(
		c[cn].area_tbl, g_connectionAreaHigh[cn], 1, other);
	const int reverse = DragonWideArea::FindAreaEntryIndex(
		c[other].area_tbl, g_connectionAreaHigh[other], 1, cn);
	if (forward >= 0 && reverse >= 0) return 1;

	if (forward < 0 && DragonWideArea::FindFirstFreeAreaSlot(
		c[cn].area_tbl, MAX_AREA_BUFFER, g_connectionAreaHigh[cn]) < 0)
	{
		MyLog(LOG_FATAL, "AREA table full: owner=%d type=1 capacity=%d (pair forward)", cn, MAX_AREA_BUFFER);
		return -1;
	}
	if (reverse < 0 && DragonWideArea::FindFirstFreeAreaSlot(
		c[other].area_tbl, MAX_AREA_BUFFER, g_connectionAreaHigh[other]) < 0)
	{
		MyLog(LOG_FATAL, "AREA table full: owner=%d type=1 capacity=%d (pair reverse)", other, MAX_AREA_BUFFER);
		return -1;
	}

	bool addedForward = false;
	if (forward < 0)
	{
		const int result = AddAreaTable(c, cn, 1, other);
		if (result < 0) return -1;
		addedForward = (result == 1);
	}
	if (reverse < 0)
	{
		const int result = AddAreaTable(c, other, 1, cn);
		if (result < 0)
		{
			if (addedForward) EraseConnectionAreaEntry(c, cn, 1, other, true);
			return -1;
		}
	}
	return 1;
}

// M2.2: apply the independent gm_hidden state to the area graph.
// hidden=1: remove every PC<->PC edge between cn and other connected players
// (both directions) and notify each side with CMD_USER_REMOVE; no other area
// type (NPC/item) is touched and Hp/bAlive/viewtype are never modified.
// hidden=0: for every connected player in ADD_AREA range, rebuild the symmetric
// player pair (sends CMD_USER_ADD back to both sides).  Safe/idempotent.
int GmDevAreaSetHidden(int cn, int hidden)
{
	if (cn < DRAGON_CONNECTIONS_START || cn >= DRAGON_MAX_CONNECTIONS_) return -1;
	int affected = 0;
	for (int other = DRAGON_CONNECTIONS_START; other < DRAGON_MAX_CONNECTIONS_; ++other)
	{
		if (other == cn) continue;
		if (connections[other].dwAgentConnectionIndex == 0) continue;
		if (connections[other].chrlst.Name[0] == '\0') continue;
		if (hidden)
		{
			affected += EraseConnectionAreaEntry(connections, other, 1, cn, true);
			affected += EraseConnectionAreaEntry(connections, cn, 1, other, true);
		}
		else
		{
			const int x = connections[other].chrlst.X;
			const int y = connections[other].chrlst.Y;
			if (x < connections[cn].chrlst.X - ADD_AREA_X || x > connections[cn].chrlst.X + ADD_AREA_X ||
			    y < connections[cn].chrlst.Y - ADD_AREA_Y || y > connections[cn].chrlst.Y + ADD_AREA_Y)
				continue;
			const bool hadReverse = DragonWideArea::FindAreaEntryIndex(
				connections[other].area_tbl, g_connectionAreaHigh[other], 1, cn) >= 0;
			if (EnsurePlayerAreaPair(connections, cn, other) < 0) continue;
			if (hadReverse) SendAddArea(connections, other, 1, cn);
			++affected;
		}
	}
	return affected;
}
// M2.2b: re-send CMD_USER_ADD for cn to every peer that currently has an area
// edge to cn. RecvUserAdd (client) replaces the existing actor, refreshing
// name_status/counselor and the native Santa equipment. Never used for self.
int GmDevAreaRefreshUser(int cn)
{
if (cn < DRAGON_CONNECTIONS_START || cn >= DRAGON_MAX_CONNECTIONS_) return -1;
if (GmDevSelfIsHidden(cn)) return 0;
int affected = 0;
for (int other = DRAGON_CONNECTIONS_START; other < DRAGON_MAX_CONNECTIONS_; ++other)
{
if (other == cn) continue;
if (connections[other].dwAgentConnectionIndex == 0) continue;
if (connections[other].state < CONNECT_JOIN) continue;
if (connections[other].chrlst.Name[0] == '\0') continue;
if (DragonWideArea::FindAreaEntryIndex(connections[other].area_tbl,
g_connectionAreaHigh[other], 1, cn) < 0) continue;
SendAddArea(connections, other, 1, cn);
++affected;
}
return affected;
}

int CheckAreaPC(t_connection c[], int cn, int ID)
{
	if (c[ID].chrlst.X >= c[cn].chrlst.X-ADD_AREA_X &&
	    c[ID].chrlst.X <= c[cn].chrlst.X+ADD_AREA_X &&
	    c[ID].chrlst.Y >= c[cn].chrlst.Y-ADD_AREA_Y &&
	    c[ID].chrlst.Y <= c[cn].chrlst.Y+ADD_AREA_Y)
	{
		if (EnsurePlayerAreaPair(c, cn, ID) < 0) return -1;
		return 1;
	}
	return 0;
}

int CheckAreaAllPC(t_connection c[], int cn)
{
	bool failed = false;
	for (int i = 0; i < PC_COUNT; ++i)
	{
		if (PC_TABLE[i].ID != cn && CheckAreaPC(c, cn, PC_TABLE[i].ID) < 0)
			failed = true;
	}

	for (int j = 0; j < NPC_COUNT; ++j)
	{
		if (NPC_TABLE[j].X >= c[cn].chrlst.X-ADD_AREA_X &&
			NPC_TABLE[j].X <= c[cn].chrlst.X+ADD_AREA_X &&
			NPC_TABLE[j].Y >= c[cn].chrlst.Y-ADD_AREA_Y &&
			NPC_TABLE[j].Y <= c[cn].chrlst.Y+ADD_AREA_Y)
		{
			if (AddAreaTable(c, cn, 2, NPC_TABLE[j].ID) < 0) failed = true;
		}
	}

	for (int k = 0; k < ITEM_COUNT; ++k)
	{
		if (ITEM_TABLE[k].X >= c[cn].chrlst.X-ADD_AREA_X &&
			ITEM_TABLE[k].X <= c[cn].chrlst.X+ADD_AREA_X &&
			ITEM_TABLE[k].Y >= c[cn].chrlst.Y-ADD_AREA_Y &&
			ITEM_TABLE[k].Y <= c[cn].chrlst.Y+ADD_AREA_Y)
		{
			if (AddAreaTable(c, cn, 3, ITEM_TABLE[k].ID) < 0) failed = true;
		}
	}
	return failed ? -1 : 1;
}

void RemoveAllPC(t_connection c[], int cn)
{
	for (int i = 0; i < PC_COUNT; ++i)
	{
		const int other = PC_TABLE[i].ID;
		if (other != cn) EraseConnectionAreaEntry(c, other, 1, cn, true);
	}
	// The reverse NPC->player tables must not retain a disconnected player.
	for (int npc = NPC_LIST_START; npc < MAX_NPC_LIST; ++npc)
	{
		if (g_npcAreaHigh[npc] > 0) EraseNpcAreaEntry(npc, 1, cn);
	}
}

int RemoveAreaAllPC(t_connection c[], int cn)
{
	for (int i = 0; i < g_connectionAreaHigh[cn]; ++i)
	{
		if (c[cn].area_tbl[i].bAlive != TRUE) continue;
		const int type = c[cn].area_tbl[i].Type;
		const int id = c[cn].area_tbl[i].ID;

		if (type == 1) // PC
		{
			const int x = c[id].chrlst.X;
			const int y = c[id].chrlst.Y;
			if (x <= c[cn].chrlst.X-REM_AREA_X ||
				x >= c[cn].chrlst.X+REM_AREA_X ||
				y <= c[cn].chrlst.Y-REM_AREA_Y ||
				y >= c[cn].chrlst.Y+REM_AREA_Y)
			{
				EraseConnectionAreaEntry(c, cn, 1, id, true);
				EraseConnectionAreaEntry(c, id, 1, cn, true);
			}
		}
		else if (type == 2) // NPC
		{
			const int x = NPCList[id].X;
			const int y = NPCList[id].Y;
			if (x <= c[cn].chrlst.X-REM_AREA_X ||
				x >= c[cn].chrlst.X+REM_AREA_X ||
				y <= c[cn].chrlst.Y-REM_AREA_Y ||
				y >= c[cn].chrlst.Y+REM_AREA_Y)
			{
				EraseConnectionAreaEntry(c, cn, 2, id, true);
				EraseNpcAreaEntry(id, 1, cn);
			}
		}
		else if (type == 3) // ITEM
		{
			const int x = ItemList[id].x;
			const int y = ItemList[id].y;
			if (x <= c[cn].chrlst.X-REM_AREA_X ||
				x >= c[cn].chrlst.X+REM_AREA_X ||
				y <= c[cn].chrlst.Y-REM_AREA_Y ||
				y >= c[cn].chrlst.Y+REM_AREA_Y)
			{
				EraseConnectionAreaEntry(c, cn, 3, id, true);
			}
		}
	}
	return 1;
}

int CheckAreaAllNPC(t_connection c[], int n)
{
	bool failed = false;
	for (int i = 0; i < PC_COUNT; ++i)
	{
		const int owner = PC_TABLE[i].ID;
		if (NPCList[n].X >= c[owner].chrlst.X-ADD_AREA_X &&
		    NPCList[n].X <= c[owner].chrlst.X+ADD_AREA_X &&
		    NPCList[n].Y >= c[owner].chrlst.Y-ADD_AREA_Y &&
			NPCList[n].Y <= c[owner].chrlst.Y+ADD_AREA_Y)
		{
			if (AddAreaTable(c, owner, 2, n) < 0) failed = true;
		}
	}
	return failed ? -1 : 1;
}

int RemoveAllNPC(t_connection c[], int n)
{
	for (int i = 0; i < PC_COUNT; ++i)
		EraseConnectionAreaEntry(c, PC_TABLE[i].ID, 2, n, true);
	// NPC reverse entries are not packets, but must leave with the NPC.
	ClearAllNpcAreaEntries(n);
	return 0;
}

int RemoveAreaAllNPC(t_connection c[], int n)
{
	for (int i = 0; i < g_npcAreaHigh[n]; ++i)
	{
		if (NPCList[n].area_tbl[i].bAlive != TRUE) continue;
		const int cn = NPCList[n].area_tbl[i].ID;
		const int x = c[cn].chrlst.X;
		const int y = c[cn].chrlst.Y;
		if (NPCList[n].X <= x-REM_AREA_X ||
			NPCList[n].X >= x+REM_AREA_X ||
			NPCList[n].Y <= y-REM_AREA_Y ||
			NPCList[n].Y >= y+REM_AREA_Y)
		{
			EraseNpcAreaEntry(n, 1, cn);
			EraseConnectionAreaEntry(c, cn, 2, n, true);
		}
	}
	return 0;
}

int CheckAreaAllItem(t_connection c[], int n)
{
	bool failed = false;
	for (int i = 0; i < PC_COUNT; ++i)
	{
		const int owner = PC_TABLE[i].ID;
		if (ItemList[n].x >= c[owner].chrlst.X-ADD_AREA_X &&
			ItemList[n].x <= c[owner].chrlst.X+ADD_AREA_X &&
			ItemList[n].y >= c[owner].chrlst.Y-ADD_AREA_Y &&
			ItemList[n].y <= c[owner].chrlst.Y+ADD_AREA_Y)
		{
			if (AddAreaTable(c, owner, 3, n) < 0) failed = true;
		}
	}
	return failed ? -1 : 1;
}

int CommandAllItem(t_connection c[], int n, int command)
{
	for (int i = 0; i < PC_COUNT; ++i)
	{
		for (int j = 0; j < GetConnectionAreaHighWater(PC_TABLE[i].ID); ++j)
		{
			if (c[PC_TABLE[i].ID].area_tbl[j].bAlive == TRUE)
			{	// Type이 아이템이면서 n번째 Item이면...
				if (c[PC_TABLE[i].ID].area_tbl[j].Type == 3 && c[PC_TABLE[i].ID].area_tbl[j].ID == n)
				{
					switch (command)
					{
					case CHANGE_IA2_DURATION_ITEM_AREA:
						{
							SendItemAttrChange(c, PC_TABLE[i].ID, n, IATTR_DURATION);
							break;
						}
					case CHANGE_IA2_LIMIT_ITEM_AREA:
						{
							SendItemAttrChange(c, PC_TABLE[i].ID, n, IATTR_LIMIT);
							break;
						}
					case CHANGE_IA2_ATTR_ITEM_AREA:
						{
							SendItemAttrChange(c, PC_TABLE[i].ID, n, IATTR_ATTR);
							break;
						}
					case CHANGE_IA2_ID_ITEM_AREA:
						{
							SendItemAttrChange(c, PC_TABLE[i].ID, n, IATTR_ID);
							break;
						}
					case CHANGE_IA2_RESERVED0_ITEM_AREA:
						{
							SendItemAttrChange( c, PC_TABLE[i].ID, n, IATTR_RESERVED0 );
							break;
						}
					case CHANGE_IA2_RESERVED1_ITEM_AREA:
						{
							SendItemAttrChange(c, PC_TABLE[i].ID, n, IATTR_RESERVED1);
							break;
						}
					case ITEM_EXPLOTION_AREA:
						{
							SendItemExplotion( PC_TABLE[i].ID, n );
							break;
						}
					}
				}
			}
		}
	}
	
	return 0;
}

int RemoveAllItem(t_connection c[], int n)
{
	for (int i = 0; i < PC_COUNT; ++i)
	{
		for (int j = 0; j < GetConnectionAreaHighWater(PC_TABLE[i].ID); ++j)
		{
			if (c[PC_TABLE[i].ID].area_tbl[j].bAlive == TRUE)
			{
				if (c[PC_TABLE[i].ID].area_tbl[j].Type == 3 && c[PC_TABLE[i].ID].area_tbl[j].ID == n)
				{
					DragonWideArea::ClearAreaSlot(c[PC_TABLE[i].ID].area_tbl,
						g_connectionAreaHigh[PC_TABLE[i].ID], j);
					SendRemoveArea(c, PC_TABLE[i].ID, 3, n);
				}
			}
		}
	}
	
	return 0;
}

int SetArea(int Cmd, int Id)
{
	if (CMD_AREA_COUNT >= MAX_CMD_AREA)
	{
		return -1;
	}

	CMD_AREA_TABLE[CMD_AREA_COUNT].Cmd = Cmd;
	CMD_AREA_TABLE[CMD_AREA_COUNT].ID  = Id;	
	++CMD_AREA_COUNT;
					
	return 1;
}

void RunArea(t_connection c[])
{	//< CSD-CN-031213
	PC_COUNT = 0;

	CUserManager::HASH_USER mpUser = g_pUserManager->GetUserSet();

	for (CUserManager::ITOR_USER i = mpUser.begin(); i != mpUser.end(); ++i)
	{
		const int idUser = i->second;
		CHARLIST* pUser = CheckServerId(idUser);

		if (pUser != NULL)
		{	
			PC_TABLE[PC_COUNT].ID = idUser;
			PC_TABLE[PC_COUNT].X = pUser->X;
			PC_TABLE[PC_COUNT].Y = pUser->Y;
			++PC_COUNT;
		}	
	}
			
	NPC_COUNT = 0;

	for (int j = NPC_LIST_START; j < MAX_NPC_LIST; ++j)
	{	// 없는 상태( REMOVE_)이면 당연히 포함할필요 없도 BUFE_상태 즉, 
		// 클라이언트에서 NPC가 사라지는 시간을 만들기 위함 Term을 위해 BUFE_상태또한 포함한다. 
		CHARLIST* pNpc = CheckNpcId(j);

		if (pNpc != NULL && pNpc->bAlive != REMOVE_ && pNpc->bAlive != BUFE_)
		{	
			NPC_TABLE[NPC_COUNT].ID = j;
			NPC_TABLE[NPC_COUNT].X	= pNpc->X;
			NPC_TABLE[NPC_COUNT].Y	= pNpc->Y;	
			++NPC_COUNT;
		}	
	}
				
	ITEM_COUNT = 0;
				
	for (int k = 0; k < MAX_ITEM_LIST; ++k)
	{		
		if (ItemList[k].bAlive == TRUE)
		{	
			ITEM_TABLE[ITEM_COUNT].ID = k;
			ITEM_TABLE[ITEM_COUNT].X = ItemList[k].x;
			ITEM_TABLE[ITEM_COUNT].Y = ItemList[k].y;
			++ITEM_COUNT;
		}	
	}		
				
	const int pending = CMD_AREA_COUNT;
	for (int l = 0; l < pending; ++l)
	{
		const int cmd = CMD_AREA_TABLE[l].Cmd;
		const int id = CMD_AREA_TABLE[l].ID;
		bool retry = false;
		switch (cmd)
		{
		case ADD_PC_AREA:
			if (CheckAreaAllPC(c, id) < 0) retry = true;
			break;
		case MOVE_PC_AREA:
			if (CheckAreaAllPC(c, id) < 0) retry = true;
			RemoveAreaAllPC(c, id);
			break;
		case REMOVE_PC_AREA:
			RemoveAllPC(c, id);
			break;
		case ADD_NPC_AREA:
			if (CheckAreaAllNPC(c, id) < 0) retry = true;
			break;
		case MOVE_NPC_AREA:
			if (CheckAreaAllNPC(c, id) < 0) retry = true;
			RemoveAreaAllNPC(c, id);
			break;
		case REMOVE_NPC_AREA:
			RemoveAllNPC(c, id);
			break;
		case ADD_ITEM_AREA:
			if (CheckAreaAllItem(c, id) < 0) retry = true;
			break;
		case CHANGE_IA2_DURATION_ITEM_AREA:
		case CHANGE_IA2_LIMIT_ITEM_AREA:
		case CHANGE_IA2_ATTR_ITEM_AREA:
		case CHANGE_IA2_ID_ITEM_AREA:
		case CHANGE_IA2_RESERVED0_ITEM_AREA:
		case CHANGE_IA2_RESERVED1_ITEM_AREA:
		case ITEM_EXPLOTION_AREA:
			CommandAllItem(c, id, cmd);
			break;
		case REMOVE_ITEM_AREA:
			RemoveAllItem(c, id);
			break;
		}
		if (retry && SetArea(cmd, id) < 0)
			MyLog(LOG_FATAL, "AREA retry queue full: cmd=%d id=%d capacity=%d", cmd, id, MAX_CMD_AREA);
	}

	// Commands appended while processing are retries for the next short tick;
	// keep them at the front without processing them again in this pass.
	if (CMD_AREA_COUNT > pending)
	{
		const int retryCount = CMD_AREA_COUNT - pending;
		memmove(CMD_AREA_TABLE, CMD_AREA_TABLE + pending, retryCount * sizeof(CMD_AREA));
		CMD_AREA_COUNT = retryCount;
	}
	else
	{
		CMD_AREA_COUNT = 0;
	}
}	//> CSD-CN-031213