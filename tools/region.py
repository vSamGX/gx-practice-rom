"""region.py   which version of the game: the variable REGION, E = US (the main one) or J = Japan"""
import os
P=os.path.dirname(os.path.dirname(os.path.abspath(__file__)));R=os.environ.get('REGION','E').upper()[:1]
if R not in 'EJ':raise SystemExit('REGION is E (US) or J (Japan)')
ID='GFZ%s01'%R;GAME=P+'/game/'+ID;CFG=P+'/reference/fzero-gx-decomp/config/'+ID+'/';B=P+'/build/'+ID;NAME={'E':'US','J':'Japanese'}[R]
ISO=os.environ.get('ISO') or {'E':'F:/GAMES/GameCube/F-Zero GX/F-Zero GX (USA).iso','J':'F:/GAMES/GameCube/FZGX_JP.iso'}[R]
