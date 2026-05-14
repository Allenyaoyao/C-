#include "raylib.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <math.h> 

#ifndef PI
#endif

#define LOGIC_WIDTH     1000
#define LOGIC_HEIGHT    600
#define GAME_AREA_W     800
#define SNAKE_SIZE      20
#define GRID_W          (GAME_AREA_W / SNAKE_SIZE)
#define GRID_H          (LOGIC_HEIGHT / SNAKE_SIZE)
#define MAX_SNAKE_LEN   (GRID_W * GRID_H)

#define U 1
#define D 2
#define L 3
#define R 4

typedef enum { STATE_AUTH, STATE_PLAYING, STATE_PAUSED, STATE_GAMEOVER, STATE_LOGVIEW } GameState;
typedef enum { FOOD_NORMAL, FOOD_BONUS, FOOD_SPEED } FoodType;

typedef struct { int x; int y; } Point;

typedef struct {
	Point body[MAX_SNAKE_LEN];
	int length;
	int status;
} Snake;

typedef struct {
	Point pos;
	FoodType type;
} Food;

typedef struct {
	int id;
	char username[32];
} User;

typedef struct {
	char name[32];
	int score;
} LeaderboardEntry;

typedef struct {
	GameState state;
	GameState previousState;
	
	User currentUser;
	Snake snake;
	Food food;
	int score;
	
	time_t startTime;
	
	float baseSpeed;
	float currentSpeed;
	float moveTimer;
	int inputQueue[3];
	int queueCount;
	LeaderboardEntry leaderboard[5];
	
	char logLines[15][128];
	int logCount;
	
	float eatAnimTimer; 
} GameContext;

GameContext game; 
float gScale = 1.0f;
Vector2 gOffset = { 0, 0 };

bool isRegisterMode = false;
bool showPassword = false;
char inputUsername[32] = {0};
char inputPassword[32] = {0};
int usernameCursor = 0;
int passwordCursor = 0;
bool focusUsername = true;
char statusMsg[64] = {0};

unsigned long HashPassword(const char *str);
int GetNextUserID();
void WriteGameLog(GameContext *ctx);
void LoadGameLogs(GameContext *ctx);
void LoadLeaderboard(GameContext *ctx);
void SaveLeaderboard(GameContext *ctx);
void UpdateLeaderboard(GameContext *ctx);
void CreateFood(GameContext *ctx);
void InitGame(GameContext *ctx);
void UpdateGame(GameContext *ctx);
void DrawGameContents(GameContext *ctx);

unsigned long HashPassword(const char *str) {
	unsigned long hash = 5381;
	int c;
	while ((c = *str++)) hash = ((hash << 5) + hash) + c; 
	return hash;
}

int GetNextUserID() {
	FILE* fp = fopen("users.txt", "r");
	if (!fp) return 1001; 
	int maxId = 1000, id;
	char u[32]; unsigned long h;
	while (fscanf(fp, "%d %s %lu", &id, u, &h) == 3) {
		if (id > maxId) maxId = id;
	}
	fclose(fp);
	return maxId + 1;
}

void WriteGameLog(GameContext *ctx) {
	FILE *fp = fopen("game_log.txt", "a");
	if (!fp) return;
	
	time_t endTime = time(NULL);
	double duration = difftime(endTime, ctx->startTime);
	
	char timeStr[64];
	struct tm *tm_info = localtime(&ctx->startTime);
	strftime(timeStr, sizeof(timeStr), "%Y-%m-%d %H:%M:%S", tm_info);
	
	fprintf(fp, "[%s] ID:%d User:%s | Dur:%.0fs | Score:%d\n", 
		timeStr, ctx->currentUser.id, ctx->currentUser.username, duration, ctx->score);
	fclose(fp);
}

void LoadGameLogs(GameContext *ctx) {
	FILE *fp = fopen("game_log.txt", "r");
	ctx->logCount = 0;
	if (!fp) return;
	
	char allLines[200][128];
	int total = 0;
	while(fgets(allLines[total], 128, fp)) {
		allLines[total][strcspn(allLines[total], "\n")] = 0; 
		total++;
		if (total >= 200) {
			for (int i = 1; i < 200; i++) strcpy(allLines[i-1], allLines[i]);
			total = 199;
		}
	}
	fclose(fp);
	
	int start = (total > 15) ? (total - 15) : 0;
	for(int i = start; i < total; i++) {
		strcpy(ctx->logLines[ctx->logCount++], allLines[i]);
	}
}

void LoadLeaderboard(GameContext *ctx) {
	for (int i=0; i<5; i++) { strcpy(ctx->leaderboard[i].name, "---"); ctx->leaderboard[i].score = 0; }
	FILE* fp = fopen("leaderboard.txt", "r");
	if (fp) {
		for (int i=0; i<5; i++) {
			if (fscanf(fp, "%s %d", ctx->leaderboard[i].name, &ctx->leaderboard[i].score) != 2) break;
		}
		fclose(fp);
	}
}

void SaveLeaderboard(GameContext *ctx) {
	FILE* fp = fopen("leaderboard.txt", "w");
	if (fp) {
		for (int i=0; i<5; i++) fprintf(fp, "%s %d\n", ctx->leaderboard[i].name, ctx->leaderboard[i].score);
		fclose(fp);
	}
}

void UpdateLeaderboard(GameContext *ctx) {
	for (int i = 0; i < 5; i++) {
		if (ctx->score > ctx->leaderboard[i].score) {
			for (int j = 4; j > i; j--) ctx->leaderboard[j] = ctx->leaderboard[j-1];
			strcpy(ctx->leaderboard[i].name, ctx->currentUser.username);
			ctx->leaderboard[i].score = ctx->score;
			break;
		}
	}
	SaveLeaderboard(ctx);
}

void RegisterNewUser() {
	int newId = GetNextUserID();
	FILE* fp = fopen("users.txt", "a");
	if (fp) {
		fprintf(fp, "%d %s %lu\n", newId, inputUsername, HashPassword(inputPassword));
		fclose(fp);
		game.currentUser.id = newId;
		strcpy(game.currentUser.username, inputUsername);
		game.state = STATE_PLAYING;
		InitGame(&game);
	}
}

bool LoginUser() {
	FILE* fp = fopen("users.txt", "r");
	if (!fp) return false;
	int fId; char fUser[32]; unsigned long fHash;
	unsigned long inputHash = HashPassword(inputPassword);
	
	while (fscanf(fp, "%d %s %lu", &fId, fUser, &fHash) == 3) {
		if (strcmp(inputUsername, fUser) == 0 && fHash == inputHash) {
			game.currentUser.id = fId;
			strcpy(game.currentUser.username, fUser);
			fclose(fp);
			return true;
		}
	}
	fclose(fp);
	return false;
}

void CreateFood(GameContext *ctx) {
	bool collision;
	do {
		collision = false;
		ctx->food.pos.x = GetRandomValue(0, GRID_W - 1);
		ctx->food.pos.y = GetRandomValue(0, GRID_H - 1);
		for (int i = 0; i < ctx->snake.length; i++) {
			if (ctx->snake.body[i].x == ctx->food.pos.x && ctx->snake.body[i].y == ctx->food.pos.y) {
				collision = true; break;
			}
		}
	} while (collision);
	
	int randType = GetRandomValue(1, 100);
	if (randType <= 70) ctx->food.type = FOOD_NORMAL;     
	else if (randType <= 90) ctx->food.type = FOOD_SPEED;  
	else ctx->food.type = FOOD_BONUS;                      
}

void InitGame(GameContext *ctx) {
	ctx->score = 0;
	ctx->baseSpeed = 0.15f;
	ctx->currentSpeed = 0.15f;
	ctx->moveTimer = 0.0f;
	ctx->queueCount = 0;
	
	ctx->eatAnimTimer = 0.0f; 
	ctx->startTime = time(NULL); 
	
	ctx->snake.length = 5;
	ctx->snake.status = R;
	for (int i = 0; i < ctx->snake.length; i++) {
		ctx->snake.body[i].x = 10 - i;
		ctx->snake.body[i].y = 10;
	}
	
	LoadLeaderboard(ctx);
	CreateFood(ctx);
}

void UpdateGame(GameContext *ctx) {
	if (IsKeyPressed(KEY_F5) && ctx->state != STATE_AUTH) {
		if (ctx->state == STATE_LOGVIEW) {
			ctx->state = ctx->previousState; 
		} else {
			ctx->previousState = ctx->state;
			ctx->state = STATE_LOGVIEW;
			LoadGameLogs(ctx);
		}
		return; 
	}
	
	if (ctx->state == STATE_LOGVIEW && IsKeyPressed(KEY_ESCAPE)) {
		ctx->state = ctx->previousState;
		return;
	}
	
	if (IsKeyPressed(KEY_P) && (ctx->state == STATE_PLAYING || ctx->state == STATE_PAUSED)) {
		if (ctx->state == STATE_PLAYING) ctx->state = STATE_PAUSED;
		else if (ctx->state == STATE_PAUSED) ctx->state = STATE_PLAYING;
	}
	
	if (ctx->state != STATE_PLAYING) return;
	
	if (ctx->eatAnimTimer > 0.0f) {
		ctx->eatAnimTimer -= GetFrameTime();
		if (ctx->eatAnimTimer < 0.0f) ctx->eatAnimTimer = 0.0f;
	}
	
	float fastSpeed = 0.04f;
	if (IsKeyDown(KEY_ENTER)) ctx->currentSpeed = fastSpeed;
	else ctx->currentSpeed = ctx->baseSpeed;
	
	int nextDir = 0;
	if (IsKeyPressed(KEY_UP)) nextDir = U;
	if (IsKeyPressed(KEY_DOWN)) nextDir = D;
	if (IsKeyPressed(KEY_LEFT)) nextDir = L;
	if (IsKeyPressed(KEY_RIGHT)) nextDir = R;
	
	if (nextDir != 0 && ctx->queueCount < 3) {
		int lastDir = (ctx->queueCount > 0) ? ctx->inputQueue[ctx->queueCount - 1] : ctx->snake.status;
		if ((nextDir == U && lastDir != D) || (nextDir == D && lastDir != U) ||
			(nextDir == L && lastDir != R) || (nextDir == R && lastDir != L)) {
			if (nextDir != lastDir) ctx->inputQueue[ctx->queueCount++] = nextDir;
		}
	}
	
	ctx->moveTimer += GetFrameTime();
	if (ctx->moveTimer >= ctx->currentSpeed) {
		ctx->moveTimer = 0.0f;
		
		if (ctx->queueCount > 0) {
			ctx->snake.status = ctx->inputQueue[0];
			for (int i = 1; i < ctx->queueCount; i++) ctx->inputQueue[i-1] = ctx->inputQueue[i];
			ctx->queueCount--;
		}
		
		int nX = ctx->snake.body[0].x;
		int nY = ctx->snake.body[0].y;
		
		if (ctx->snake.status == U) nY--; 
		else if (ctx->snake.status == D) nY++;
		else if (ctx->snake.status == L) nX--; 
		else if (ctx->snake.status == R) nX++;
		
		bool isGameOver = false;
		if (nX < 0 || nX >= GRID_W || nY < 0 || nY >= GRID_H) isGameOver = true;
		for (int i = 0; i < ctx->snake.length - 1; i++) { 
			if (ctx->snake.body[i].x == nX && ctx->snake.body[i].y == nY) isGameOver = true; 
		}
		
		if (isGameOver) {
			ctx->state = STATE_GAMEOVER;
			UpdateLeaderboard(ctx);
			WriteGameLog(ctx); 
			return;
		}
		
		if (nX == ctx->food.pos.x && nY == ctx->food.pos.y) {
			if (ctx->food.type == FOOD_NORMAL) { ctx->score += 10; }
			else if (ctx->food.type == FOOD_BONUS) { ctx->score += 30; }
			else if (ctx->food.type == FOOD_SPEED) { ctx->score += 15; if (ctx->baseSpeed > 0.05f) ctx->baseSpeed -= 0.015f; }
			ctx->snake.length++; 
			
			ctx->eatAnimTimer = 0.3f; 
			
			CreateFood(ctx);
		}
		
		for (int i = ctx->snake.length - 1; i > 0; i--) {
			ctx->snake.body[i] = ctx->snake.body[i-1];
		}
		ctx->snake.body[0].x = nX;
		ctx->snake.body[0].y = nY;
	}
}

void DrawSidebar(GameContext *ctx) {
	DrawRectangle(GAME_AREA_W, 0, 200, LOGIC_HEIGHT, (Color){ 45, 45, 48, 255 });
	DrawLineEx((Vector2){(float)GAME_AREA_W, 0}, (Vector2){(float)GAME_AREA_W, (float)LOGIC_HEIGHT}, 3, DARKGRAY);
	int startX = GAME_AREA_W + 20;
	
	DrawText("CONTROLS", startX, 40, 22, YELLOW);
	DrawLine(startX, 70, startX + 160, 70, GRAY);
	DrawText("MOVE: ARROWS", startX, 90, 14, LIGHTGRAY);
	DrawText("PAUSE: [P]", startX, 115, 14, LIGHTGRAY);
	DrawText("RESTART: [R]", startX, 140, 14, LIGHTGRAY);
	DrawText("BOOST: [ENTER]", startX, 165, 14, ORANGE); 
	
	DrawRectangle(startX - 5, 195, 170, 25, Fade(BLUE, 0.3f));
	DrawText("F5: SHOW USER LOG", startX, 200, 14, SKYBLUE); 
	
	DrawText("PLAYER:", startX, 250, 16, WHITE);
	DrawText(TextFormat("[%d] %s", ctx->currentUser.id, ctx->currentUser.username), startX, 270, 18, GREEN);
	DrawText(TextFormat("SCORE: %04d", ctx->score), startX, 300, 20, ORANGE);
	
	DrawText("LEADERBOARD", startX, 360, 18, YELLOW);
	for (int i = 0; i < 5; i++) {
		DrawText(TextFormat("%d. %s", i+1, ctx->leaderboard[i].name), startX, 390 + i*25, 14, LIGHTGRAY);
		DrawText(TextFormat("%d", ctx->leaderboard[i].score), startX + 130, 390 + i*25, 14, ORANGE);
	}
}

void DrawAuthUI() {
	ClearBackground(LIGHTGRAY);
	DrawText(isRegisterMode ? "CREATE ACCOUNT" : "USER LOGIN", LOGIC_WIDTH/2 - 110, 80, 30, DARKBLUE);
	Rectangle uBox = { LOGIC_WIDTH/2 - 150, 200, 300, 40 };
	Rectangle pBox = { LOGIC_WIDTH/2 - 150, 300, 300, 40 };
	Rectangle eyeBtn = { LOGIC_WIDTH/2 + 160, 300, 55, 40 };
	Rectangle modeBtn = { LOGIC_WIDTH/2 - 150, 450, 300, 30 };
	
	Vector2 mouse = GetMousePosition();
	Vector2 logicalMouse = { (mouse.x - gOffset.x) / gScale, (mouse.y - gOffset.y) / gScale };
	
	if (IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) {
		if (CheckCollisionPointRec(logicalMouse, uBox)) focusUsername = true;
		else if (CheckCollisionPointRec(logicalMouse, pBox)) focusUsername = false;
		else if (CheckCollisionPointRec(logicalMouse, eyeBtn)) showPassword = !showPassword;
		else if (CheckCollisionPointRec(logicalMouse, modeBtn)) { isRegisterMode = !isRegisterMode; strcpy(statusMsg, ""); }
	}
	
	DrawRectangleRec(uBox, WHITE); DrawRectangleLinesEx(uBox, 2, focusUsername ? BLUE : GRAY);
	DrawText("USERNAME:", uBox.x, 175, 18, DARKGRAY); 
	DrawText(inputUsername, uBox.x + 10, 210, 20, BLACK);
	
	DrawRectangleRec(pBox, WHITE); DrawRectangleLinesEx(pBox, 2, !focusUsername ? BLUE : GRAY);
	DrawText("PASSWORD:", pBox.x, 275, 18, DARKGRAY);
	if (showPassword) DrawText(inputPassword, pBox.x + 10, 310, 20, BLACK);
	else { char s[32]={0}; for(int i=0; i<(int)strlen(inputPassword); i++) s[i]='*'; DrawText(s, pBox.x + 10, 310, 20, BLACK); }
	
	DrawRectangleRec(eyeBtn, showPassword ? DARKBLUE : GRAY);
	DrawText(showPassword ? "HIDE" : "SHOW", eyeBtn.x+8, eyeBtn.y+13, 14, WHITE);
	DrawText(isRegisterMode ? "BACK TO LOGIN" : "NO ACCOUNT? REGISTER", modeBtn.x + 40, modeBtn.y, 18, DARKGRAY);
	
	if (strlen(statusMsg) > 0) DrawText(statusMsg, uBox.x + 80, 380, 18, RED);
	
	int k = GetCharPressed();
	while (k > 0) {
		if (k >= 32 && k <= 125) {
			if (focusUsername && usernameCursor < 30) { inputUsername[usernameCursor++] = (char)k; inputUsername[usernameCursor] = 0; }
			else if (!focusUsername && passwordCursor < 30) { inputPassword[passwordCursor++] = (char)k; inputPassword[passwordCursor] = 0; }
		}
		k = GetCharPressed();
	}
	if (IsKeyPressed(KEY_TAB)) focusUsername = !focusUsername;
	if (IsKeyPressed(KEY_BACKSPACE)) {
		if (focusUsername && usernameCursor > 0) inputUsername[--usernameCursor] = 0;
		else if (!focusUsername && passwordCursor > 0) inputPassword[--passwordCursor] = 0;
	}
	if (IsKeyPressed(KEY_ENTER) && game.state == STATE_AUTH) {
		if (strlen(inputUsername) > 0 && strlen(inputPassword) > 0) {
			if (isRegisterMode) RegisterNewUser();
			else { if (LoginUser()) { game.state = STATE_PLAYING; InitGame(&game); } else strcpy(statusMsg, "INVALID LOGIN"); }
		}
	}
}

void DrawGameContents(GameContext *ctx) {
	if (ctx->state == STATE_AUTH) {
		DrawAuthUI();
	} else {
		ClearBackground(RAYWHITE);
		for (int x = 0; x <= GAME_AREA_W; x += 50) DrawLine(x, 0, x, LOGIC_HEIGHT, (Color){ 200, 200, 200, 40 });
		for (int y = 0; y <= LOGIC_HEIGHT; y += 50) DrawLine(0, y, LOGIC_WIDTH, y, (Color){ 200, 200, 200, 40 });
		
		DrawText(TextFormat("*** %s IS PLAYING ***", ctx->currentUser.username), GAME_AREA_W/2 - 100, 15, 24, Fade(DARKBLUE, 0.7f));
		
		Color baseFoodColor;
		if (ctx->food.type == FOOD_NORMAL) baseFoodColor = RED;
		else if (ctx->food.type == FOOD_BONUS) baseFoodColor = GOLD;
		else baseFoodColor = BLUE;
		
		float pulse = (sin(GetTime() * 8.0f) + 1.0f) * 0.5f; 
		float currentFoodRadius = 7.0f + pulse * 3.0f;       
		
		Vector2 fPos = { ctx->food.pos.x * SNAKE_SIZE + 10, ctx->food.pos.y * SNAKE_SIZE + 10 };
		DrawCircleV(fPos, currentFoodRadius + 4.0f, Fade(baseFoodColor, 0.3f));
		DrawCircleV(fPos, currentFoodRadius, baseFoodColor);
		
		for (int i = 0; i < ctx->snake.length; i++) {
			if (i == 0) {
				unsigned char gValue = 180 + (unsigned char)(sin(GetTime() * 15.0f) * 75.0f);
				Color headColor = (Color){ 0, gValue, 0, 255 };
				
				float headSize = 19.0f;
				float offset = 0.0f;
				
				if (ctx->eatAnimTimer > 0.0f) {
					float t = ctx->eatAnimTimer / 0.3f; 
					float expand = sin(t * PI) * 8.0f;  
					headSize += expand;
					offset = expand / 2.0f;             
				}
				
				DrawRectangle(ctx->snake.body[i].x * SNAKE_SIZE - (int)offset + 1, 
					ctx->snake.body[i].y * SNAKE_SIZE - (int)offset + 1, 
					(int)headSize, (int)headSize, headColor);
				
				DrawRectangle(ctx->snake.body[i].x * SNAKE_SIZE + 4 - (int)(offset/2), ctx->snake.body[i].y * SNAKE_SIZE + 4 - (int)(offset/2), 4, 4, BLACK);
				DrawRectangle(ctx->snake.body[i].x * SNAKE_SIZE + 12 + (int)(offset/2), ctx->snake.body[i].y * SNAKE_SIZE + 4 - (int)(offset/2), 4, 4, BLACK);
				
			} else {
				DrawRectangle(ctx->snake.body[i].x * SNAKE_SIZE + 1, ctx->snake.body[i].y * SNAKE_SIZE + 1, 18, 18, GREEN);
			}
		}
		
		DrawSidebar(ctx);
		
		if (ctx->state == STATE_PAUSED) {
			DrawRectangle(0, 0, GAME_AREA_W, LOGIC_HEIGHT, Fade(BLACK, 0.4f));
			DrawText("PAUSED", GAME_AREA_W/2 - 60, LOGIC_HEIGHT/2 - 20, 40, WHITE);
		}
		
		if (ctx->state == STATE_GAMEOVER) {
			DrawRectangle(0, 0, GAME_AREA_W, LOGIC_HEIGHT, Fade(RAYWHITE, 0.8f));
			DrawText("GAME OVER", GAME_AREA_W/2 - 100, 250, 40, MAROON);
			
			if (IsKeyPressed(KEY_R)) {
				ctx->state = STATE_PLAYING;
				InitGame(ctx); 
			}
		}
		
		if (ctx->state == STATE_LOGVIEW) {
			DrawRectangle(0, 0, GAME_AREA_W, LOGIC_HEIGHT, Fade(BLACK, 0.9f));
			DrawText("--- SYSTEM GAME LOGS (LAST 15) ---", 40, 50, 24, YELLOW);
			
			if (ctx->logCount == 0) {
				DrawText("NO LOGS FOUND YET.", 40, 100, 16, GRAY);
			} else {
				for (int i = 0; i < ctx->logCount; i++) {
					DrawText(ctx->logLines[i], 40, 100 + i*25, 14, LIGHTGRAY);
				}
			}
			DrawText("PRESS [F5] OR [ESC] TO CLOSE", 40, 540, 20, SKYBLUE);
		}
	}
}

int main() {
	SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT);
	InitWindow(LOGIC_WIDTH, LOGIC_HEIGHT, "Snake Game - SWE Final Edition");
	SetTargetFPS(60);
	
	game.state = STATE_AUTH;
	
	RenderTexture2D target = LoadRenderTexture(LOGIC_WIDTH, LOGIC_HEIGHT);
	SetTextureFilter(target.texture, TEXTURE_FILTER_BILINEAR);
	
	while (!WindowShouldClose()) {
		UpdateGame(&game);
		
		gScale = (float)GetScreenWidth() / LOGIC_WIDTH;
		if ((float)GetScreenHeight() / LOGIC_HEIGHT < gScale) gScale = (float)GetScreenHeight() / LOGIC_HEIGHT;
		gOffset.x = (GetScreenWidth() - (LOGIC_WIDTH * gScale)) * 0.5f;
		gOffset.y = (GetScreenHeight() - (LOGIC_HEIGHT * gScale)) * 0.5f;
		
		BeginTextureMode(target);
		DrawGameContents(&game);
		EndTextureMode();
		
		BeginDrawing();
		ClearBackground(BLACK);
		DrawTexturePro(target.texture, 
			(Rectangle){ 0.0f, 0.0f, (float)target.texture.width, (float)-target.texture.height },
			(Rectangle){ gOffset.x, gOffset.y, LOGIC_WIDTH * gScale, LOGIC_HEIGHT * gScale },
			(Vector2){ 0, 0 }, 0.0f, WHITE);
		EndDrawing();
	}
	
	UnloadRenderTexture(target);
	CloseWindow();
	return 0;
}
