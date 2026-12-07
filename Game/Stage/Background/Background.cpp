#include ".\background.h"
#include "../Stage.h"
#include "../Boss/Boss.h"
#include "../../Game.h"
#include "../../../gameLib/CommonFunction/CommonFunctionGraphic.h"
#include <algorithm>
#include <cstring>

namespace th5w{

CBackground::CBackground(CStage *pStage)
{
	m_mapTileIdxArray=NULL;
	m_pStage=pStage;
	Initialize();
}

CBackground::~CBackground(void)
{
	if (m_stage5StarComposite) m_stage5StarComposite->Destroy();
#ifdef __EMSCRIPTEN__
 if(m_tileAtlas)m_tileAtlas->Destroy();
#endif
	if (m_mapTileIdxArray)
		delete[] m_mapTileIdxArray;
	m_mapTileIdxArray=NULL;
}

void CBackground::Initialize()
{
	delete[] m_mapTileIdxArray;
	m_mapTileIdxArray=NULL;
	if (m_pStage->m_pStageRes->m_stageMap!=NULL)
	{
		int nBlock=m_pStage->m_pStageRes->m_pStageStd->m_nBGBlockIdx;
		m_mapTileIdxArray=new unsigned char[nBlock*5*24];
		for (int i=0;i<nBlock;i++)
		{
			// TH04 STD section IDs are direct indices (not doubled as in TH05).
			int blockIdx=m_pStage->m_pStageRes->m_pStageStd->m_pBGBlockIdxArray[i];
			if (blockIdx<0||blockIdx>=32) blockIdx=0;
			unsigned char *ptr=m_pStage->m_pStageRes->m_stageMap+blockIdx*320;
			for (int j=0;j<5;j++)
			{
				for (int k=0;k<24;k++)
				{
					int v=ptr[k*2]+ptr[k*2+1]*256;
					int x=(v%80*8-576)/16;
					int y=(v/80)/16;
					int patternIdx=x*25+y;
					int maxTiles=m_pStage->m_pStageRes->m_mpnArray.NImage();
					if (patternIdx<0||(maxTiles>0&&patternIdx>=maxTiles)) patternIdx=0;
					m_mapTileIdxArray[i*120+(4-j)*24+k]=(unsigned char)patternIdx;
				}
				ptr+=64;
			}
		}
	}
#ifdef __EMSCRIPTEN__
 if(m_tileAtlas){m_tileAtlas->Destroy();m_tileAtlas=nullptr;}
 if(m_pStage->m_pStageRes->m_mpnArray.NImage()){
  m_tileAtlas=C2DImage::Create2DImage(256,256);auto* pixels=m_tileAtlas->GetDataPointer();
  unsigned char tile[16*16*4];
  for(int n=0;n<m_pStage->m_pStageRes->m_mpnArray.NImage();n++){
   glBindTexture(GL_TEXTURE_2D,m_pStage->m_pStageRes->m_mpnArray.GetImagePtr(n)->GetTexID());
   glGetTexImage(GL_TEXTURE_2D,0,GL_RGBA,GL_UNSIGNED_BYTE,tile);
   for(int row=0;row<16;row++)memcpy(pixels+(((n/16)*16+row)*256+(n%16)*16)*4,tile+row*16*4,16*4);
  }
  m_tileAtlas->UploadToTexture();
 }
#endif
	m_curPos=0;
	{
		const auto* std=m_pStage->m_pStageRes->m_pStageStd;
		// std_load assigns the chunk's count byte, not its first speed.
		m_curSpeed=std->m_nBGScroolSpeed;
	}
	m_curDeltaPixel=0;
	m_scrollFraction=0;
	m_scrollLine=m_previousTileRow=m_tileRowInSection=0;
	m_speedCursor=4;
	m_bDraw=true;
	m_bForceDraw=false;
	const int starY[3]={320,40,190}; // th04_main.asm's stage initialization.
	for (int i=0;i<3;i++) m_stage5StarY[i]=starY[i]<<4;
	if (CGame::GVar().m_playStage==4 && m_pStage->m_pStageRes->m_hasStage5StarMask) {
		m_stage5StarPixels.assign(384*368*4,0);
		if (!m_stage5StarComposite) {
			m_stage5StarComposite=C2DImage::Create2DImage(384,368);
			memset(m_stage5StarComposite->GetDataPointer(),0,384*368*4);
			// C2DImage allocates a 512x512 POT texture, retaining 384x368 UVs.
			m_stage5StarComposite->UploadToTexture();
		}
	}
}

void CBackground::Step()
{
	if (CGame::GVar().m_playStage==4) {
		const bool bossBackdrop=m_pStage->m_pBoss!=NULL &&
			m_pStage->m_pBoss->GetCurPhase()>=1 && m_pStage->m_pBoss->GetCurPhase()<0xfe;
		if (!bossBackdrop) for (int s=0;s<3;s++) {
			// Native stage5_render increments before blitting, including frame 0.
			m_stage5StarY[s]+=4<<4;
			if (m_stage5StarY[s]>=(400<<4)) m_stage5StarY[s]-=400<<4;
		}
	}
	// sub_CCD6 runs at frame end; enemies consume this delta next frame.
	m_curDeltaPixel=0;
	m_scrollFraction=static_cast<unsigned char>(m_scrollFraction+m_curSpeed);
	if (m_scrollFraction>=16) {
		m_curDeltaPixel=m_scrollFraction>>4;
		m_scrollFraction&=15;
		m_scrollLine-=m_curDeltaPixel;
		if (m_scrollLine<0) m_scrollLine+=400;
		m_curPos+=m_curDeltaPixel*16;
	}
	// sub_B835: the first changed row underflows 0 -> 4 and reads speed[5].
	if (m_curDeltaPixel && m_curSpeed && m_scrollLine/16!=m_previousTileRow) {
		m_previousTileRow=m_scrollLine/16;
		if (--m_tileRowInSection<0) {
			m_tileRowInSection=4;
			++m_speedCursor;
			const auto* std=m_pStage->m_pStageRes->m_pStageStd;
			m_curSpeed=m_speedCursor<std->m_nBGScroolSpeed
				? std->m_pBGScrollSpeedArray[m_speedCursor] : 0;
			if (!m_curSpeed) m_scrollLine=0;
		}
	}
}

void CBackground::Draw()
{
	if (m_bDraw==false || m_mapTileIdxArray==NULL)
		return;

	glEnable(GL_TEXTURE_2D);
	glMatrixMode(GL_PROJECTION);
	glPushMatrix();
	glLoadIdentity();
	gluOrtho2D(0,CGame::s_pCurGame->m_windowWidth,
			   0,CGame::s_pCurGame->m_windowHeight);
	glMatrixMode(GL_MODELVIEW);
	glPushMatrix();
	glLoadIdentity();

	glTexEnvf(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_REPLACE);

	glDisable(GL_DEPTH_TEST);
	glDisable(GL_BLEND);

	unsigned char *ptr=m_mapTileIdxArray;
	int baseRow=0,yOff=0;
	if (m_bForceDraw==false)
	{
		// Gameplay follows the unmodified speed stream. Clamp only the view.
		const int maxRow=m_pStage->m_pStageRes->m_pStageStd->m_nBGBlockIdx*5-25;
		baseRow=std::clamp(m_curPos/256,0,std::max(0,maxRow));
		ptr+=baseRow*24;
		yOff=m_curPos%256/16;
	}
#ifdef __EMSCRIPTEN__
 if(m_tileAtlas){
  glBindTexture(GL_TEXTURE_2D,m_tileAtlas->GetTexID());glBegin(GL_QUADS);
  for(int i=0;i<25;i++)for(int j=0;j<24;j++){
   const int tile=*ptr++;const float u=(tile%16)/16.f,v=(tile/16)/16.f;
   const float x=float(m_pStage->m_playAreaUpperLeftX+j*16);
   const float top=float(m_pStage->m_playAreaUpperLeftY-16+(24-i)*16+yOff);
   const float y=CGame::s_pCurGame->m_gameWindow.m_height-1-top-15;
   glTexCoord2f(u,v);glVertex2f(x,y);glTexCoord2f(u+1/16.f,v);glVertex2f(x+16,y);
   glTexCoord2f(u+1/16.f,v+1/16.f);glVertex2f(x+16,y+16);glTexCoord2f(u,v+1/16.f);glVertex2f(x,y+16);
  }
  glEnd();
 } else
#endif
	for (int i=0;i<25;i++)
		for (int j=0;j<24;j++)
		{
			GLuint texID=m_pStage->m_pStageRes->m_mpnArray.GetImagePtr(*ptr)->GetTexID();
			float drawX=(float)m_pStage->m_playAreaUpperLeftX+j*16;
			float drawY=(float)m_pStage->m_playAreaUpperLeftY-16+(24-i)*16+yOff;
			drawY=CGame::s_pCurGame->m_gameWindow.m_height-1-drawY-(16-1);
			glBindTexture(GL_TEXTURE_2D,texID);
			glBegin(GL_QUADS);
				glTexCoord2d(0,0);
				glVertex2f(drawX,drawY);
				glTexCoord2d(1,0);
				glVertex2f(drawX+16,drawY);
				glTexCoord2d(1,1);
				glVertex2f(drawX+16,drawY+16);
				glTexCoord2d(0,1);
				glVertex2f(drawX,drawY+16);
			glEnd();

			ptr++;
		}
	glPopMatrix();
	glMatrixMode(GL_PROJECTION);
	glPopMatrix();

	// Stage 4 Mugenkan corridor barn-door lighting effect (ReC98 th04/main/stage/stages.cpp:stage4_render)
	if (CGame::GVar().m_playStage==3)
	{
		const int frame=m_pStage->GetCurFrameCount();
		if (frame<1728)
		{
			const float x0=float(m_pStage->m_playAreaUpperLeftX);
			const float y0=float(m_pStage->m_playAreaUpperLeftY);
			if (frame<1664)
			{
				CCommonFunctionGraphic::DrawRectangle(x0,y0,x0+384.0f,y0+368.0f,0,0,0,0.48f);
			}
			else
			{
				const int step=(frame-1664)/4; // 0..15 across two 8-cel waves
				const float litHalf=(step<8) ? float((step+1)*24) : float((step-7)*24);
				const float baseAlpha=(step<8) ? 0.48f : 0.24f;
				const float litAlpha=(step<8) ? 0.24f : 0.0f;
				if (litAlpha>0.0f)
					CCommonFunctionGraphic::DrawRectangle(x0+192.0f-litHalf,y0,x0+192.0f+litHalf,y0+368.0f,0,0,0,litAlpha);
				if (192.0f-litHalf>0.0f)
				{
					CCommonFunctionGraphic::DrawRectangle(x0,y0,x0+192.0f-litHalf,y0+368.0f,0,0,0,baseAlpha);
					CCommonFunctionGraphic::DrawRectangle(x0+192.0f+litHalf,y0,x0+384.0f,y0+368.0f,0,0,0,baseAlpha);
				}
			}
		}
	}

	// stage5_render / cdg_put_plane_roll_8: OR PL_B into VRAM plane E,
	// preserving all other background index bits (including invisible stripes).
	if (CGame::GVar().m_playStage==4 && m_stage5StarComposite)
	{
		const bool bossBackdrop=m_pStage->m_pBoss!=NULL &&
			m_pStage->m_pBoss->GetCurPhase()>=1 && m_pStage->m_pBoss->GetCurPhase()<0xfe;
		const auto& res=*m_pStage->m_pStageRes;
		if (!bossBackdrop && res.m_hasStage5StarMask && !res.m_stage5TileIndices.empty()) {
			constexpr int starW=96,starH=80,playW=384,playH=368;
			constexpr int margin=(playW-starW*3)/6,stride=margin*2+starW;
			std::fill(m_stage5StarPixels.begin(),m_stage5StarPixels.end(),0);
			for (int s=0;s<3;s++) {
				// scroll_subpixel_y_to_vram_seg1 adds scroll_line for VRAM;
				// the displayed raster subtracts it again. Work in screen space.
				int top=(m_stage5StarY[s]>>4)+16-starH/2;
				if (top<0) top+=400;
				const int left=margin+s*stride;
				for (int wrapOffset : {0,-400}) {
					const int localTop=top-16+wrapOffset;
					for (int sy=0;sy<starH;sy++) {
						const int py=localTop+sy;
						if (py<0 || py>=playH) continue;
						// Invert the tile quads above, sharing their exact baseRow/yOff.
						const int tileY=py+16-yOff;
						const int mapRow=baseRow+24-tileY/16;
						const int pixelY=15-tileY%16; // CMPNFile's bottom-up rows.
						for (int sx=0;sx<starW;sx++) {
							// CDG row 0 is at top+79; row 79 is at top (no 1px shift).
							const int bit=(starH-1-sy)*starW+sx;
							if (!(res.m_stage5StarMask[bit/8]&(0x80>>(bit%8)))) continue;
							const int px=left+sx;
							if (px<0 || px>=playW) continue;
							const int tile=m_mapTileIdxArray[mapRow*24+px/16];
							const int idx=res.m_stage5TileIndices[tile*256+pixelY*16+px%16];
							auto* out=m_stage5StarPixels.data()+((playH-1-py)*playW+px)*4;
							memcpy(out,res.m_palette+((idx|8)*3),3);
							out[3]=255;
						}
					}
				}
			}
			glBindTexture(GL_TEXTURE_2D,m_stage5StarComposite->GetTexID());
			// Packed rows are 384 pixels, not the backing texture's POT width 512.
			glTexSubImage2D(GL_TEXTURE_2D,0,0,0,playW,playH,GL_RGBA,GL_UNSIGNED_BYTE,
				m_stage5StarPixels.data());
			m_stage5StarComposite->Draw(float(m_pStage->m_playAreaUpperLeftX),
				float(m_pStage->m_playAreaUpperLeftY));
		}
	}
}

void CBackground::SetTileAtPlayfield(int localX, int localY, unsigned char tileIdx)
{
	if (!m_mapTileIdxArray || !m_pStage || !m_pStage->m_pStageRes || !m_pStage->m_pStageRes->m_pStageStd)
		return;
	const int nRows = m_pStage->m_pStageRes->m_pStageStd->m_nBGBlockIdx * 5;
	const int col = localX / 16;
	if (col < 0 || col >= 24) return;
	const int yOff = m_bForceDraw ? 0 : ((m_curPos % 256) / 16);
	const int baseRow = m_bForceDraw ? 0 : std::clamp(m_curPos/256,0,std::max(0,nRows-25));
	// Draw puts row i at screen top = playAreaY - 16 + (24 - i) * 16 + yOff
	// => localY = -16 + (24 - i) * 16 + yOff => (24 - i) = (localY + 16 - yOff) / 16
	const int rowFromTop = (localY + 16 - yOff) / 16;
	const int i = 24 - rowFromTop;
	const int absRow = baseRow + i;
	if (absRow >= 0 && absRow < nRows)
		m_mapTileIdxArray[absRow * 24 + col] = tileIdx;
}

}










