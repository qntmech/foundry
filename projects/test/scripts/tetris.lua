-- Tetris, built entirely through Foundry's automation API.
--
-- The engine knows entities, transforms, meshes, input and Lua. It knows
-- nothing about Tetris: every rule below is script. Cells are created with
-- CreateEntity, given a body with AddMeshRenderer and SetColor, moved with
-- SetPosition, and destroyed with DestroyEntity when a line clears.
--
-- Attach it:
--     AddScript(CreateEntity("TetrisGame"), "scripts/tetris.lua")
-- or run the sample headlessly:
--     FoundryEditor.exe --project projects/test --headless --script scripts/tetris_bootstrap.lua
--
-- AddMeshRenderer and SetColor are editor bindings, so where they are absent
-- the game degrades to logic-only -- cells become invisible entities and the
-- rules still run. That is deliberate rather than defensive: it lets the Catch2
-- suite drive a real game through ScriptComponent with no GPU and no window.

-- ---------------------------------------------------------------------------
-- Configuration
-- ---------------------------------------------------------------------------

local BoardWidth = 10
local BoardHeight = 20
local CellSize = 1.0

-- Rows a piece falls per second-scale interval at level 1, and how many clears
-- it takes to raise a level.
local BaseDropInterval = 0.75
local RowsPerLevel = 10
local MinDropInterval = 0.08

-- Score for clearing 0..4 lines at once, classic NES table.
local LineScores = { 0, 100, 300, 500, 800 }

-- Resolved project-relative, like every other path in a .fscene.
local CubeMesh = "../../assets/models/cube.gltf"

-- One albedo per tetromino kind so a player can tell pieces apart. The scene
-- loader writes this same property from JSON; the binding just exposes it.
local Palette = {
	I = { 0.20, 0.80, 0.90 },
	J = { 0.25, 0.40, 0.90 },
	L = { 0.95, 0.60, 0.20 },
	O = { 0.95, 0.85, 0.25 },
	S = { 0.35, 0.85, 0.35 },
	T = { 0.75, 0.35, 0.85 },
	Z = { 0.90, 0.30, 0.30 },
}

local PieceKinds = { "I", "J", "L", "O", "S", "T", "Z" }

-- Shapes are square 0/1 matrices, so rotating a piece is a matrix rotation
-- (transpose, then reverse the rows) that keeps it inside its own bounding box
-- and needs no per-piece rotation tables.
local Shapes = {
	I = { { 0, 0, 0, 0 }, { 1, 1, 1, 1 }, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } },
	J = { { 1, 0, 0 }, { 1, 1, 1 }, { 0, 0, 0 } },
	L = { { 0, 0, 1 }, { 1, 1, 1 }, { 0, 0, 0 } },
	O = { { 1, 1 }, { 1, 1 } },
	S = { { 0, 1, 1 }, { 1, 1, 0 }, { 0, 0, 0 } },
	T = { { 0, 1, 0 }, { 1, 1, 1 }, { 0, 0, 0 } },
	Z = { { 1, 1, 0 }, { 0, 1, 1 }, { 0, 0, 0 } },
}

-- Pieces spawn just under the ceiling; cells above the ceiling are legal.
local SpawnRow = BoardHeight - 2

-- ---------------------------------------------------------------------------
-- Deterministic randomness
-- ---------------------------------------------------------------------------
-- math.random() would make the piece queue unreproducible, so a test could
-- only assert "something happened". A fixed-seed linear congruential
-- generator gives the same game on every run: same seed, same board.

local RngState = 20270101

local function NextRandom()
	-- The product stays inside int64 for any seed below 2^31, so Lua's integer
	-- arithmetic is exact here rather than falling back to floats.
	RngState = (RngState * 1103515245 + 12345) % 2147483648
	return RngState / 2147483648
end

local function PickPieceKind()
	return PieceKinds[math.floor(NextRandom() * #PieceKinds) + 1]
end

-- ---------------------------------------------------------------------------
-- Published state
-- ---------------------------------------------------------------------------
-- _G is how the existing scripts report to their host, and a test reads the
-- outcome of a run straight off it.

local State = {
	score = 0,
	lines = 0,
	pieces = 0,
	level = 1,
	gameOver = false,
	destroyedName = "",
}

_G.Tetris = State

-- Autoplay drives the piece queue with a heuristic until a key is pressed, at
-- which point the keyboard takes over. 'a' hands control back.
local AutoPlay = true
local PlayerControlled = false

-- ---------------------------------------------------------------------------
-- Board
-- ---------------------------------------------------------------------------
-- Grid and CellEntities are indexed [row][column], 1-based, with row 1 the
-- floor. Piece positions are 0-based, so every board access adds one.

local Grid = {}
local CellEntities = {}
local PieceEntities = {}
local Active = nil
local DropTimer = 0.0

local function NewRow()
	local row = {}
	for column = 1, BoardWidth do
		row[column] = 0
	end
	return row
end

local function ResetBoard()
	Grid = {}
	CellEntities = {}
	for row = 1, BoardHeight do
		Grid[row] = NewRow()
		CellEntities[row] = {}
	end
end

-- World position of a cell. The well is centred on the origin and stands in
-- the XY plane with its floor at y = 0, so a board cell maps straight onto a
-- transform: column 0 is the leftmost cell, row 0 the floor.
local function CellPosition(column, row)
	return (column - (BoardWidth - 1) * 0.5) * CellSize, (row + 0.5) * CellSize, 0.0
end

-- ---------------------------------------------------------------------------
-- Geometry
-- ---------------------------------------------------------------------------

local function RotateClockwise(matrix)
	local size = #matrix
	local rotated = {}
	for y = 1, size do
		rotated[y] = {}
		for x = 1, size do
			rotated[y][x] = matrix[size - x + 1][y]
		end
	end
	return rotated
end

-- The filled cells of a matrix as 0-based { dx, dy } offsets from its origin.
local function CellsOf(matrix)
	local cells = {}
	for y = 1, #matrix do
		for x = 1, #matrix do
			if matrix[y][x] == 1 then
				cells[#cells + 1] = { x - 1, y - 1 }
			end
		end
	end
	return cells
end

-- True when any cell of a piece at (column, row) leaves the well or lands on a
-- settled cell. Above the ceiling is legal so pieces can spawn overlapping it.
local function Collides(column, row, cells)
	for _, cell in ipairs(cells) do
		local x = column + cell[1]
		local y = row + cell[2]
		if x < 0 or x >= BoardWidth or y < 0 then
			return true
		end
		if y < BoardHeight and Grid[y + 1][x + 1] ~= 0 then
			return true
		end
	end
	return false
end

-- Walks a piece down from `fromRow` and returns the row it comes to rest at.
local function LandingRow(column, cells, fromRow)
	local row = fromRow
	while row - 1 >= 0 and not Collides(column, row - 1, cells) do
		row = row - 1
	end
	return row
end

-- ---------------------------------------------------------------------------
-- Entities
-- ---------------------------------------------------------------------------
-- The renderer bindings only exist in the editor. Where they are absent the
-- cell stays an invisible entity and the game runs as pure logic.

local function MakeCell(name, color)
	local entity = CreateEntity(name)
	if AddMeshRenderer then
		AddMeshRenderer(entity, CubeMesh)
	end
	if SetColor then
		SetColor(entity, color[1], color[2], color[3], 1.0)
	end
	return entity
end

local function PlaceEntity(entity, column, row)
	local x, y, z = CellPosition(column, row)
	entity:SetPosition(x, y, z)
end

-- Moves the four falling-piece entities to match the active piece.
local function SyncPieceEntities()
	if Active == nil then
		return
	end

	local cells = CellsOf(Active.shape)
	for index, entity in ipairs(PieceEntities) do
		local cell = cells[index]
		if cell ~= nil and entity:IsValid() then
			PlaceEntity(entity, Active.column + cell[1], Active.row + cell[2])
		end
	end
end

local function DestroyPieceEntities()
	for _, entity in ipairs(PieceEntities) do
		if entity:IsValid() then
			DestroyEntity(entity)
		end
	end
	PieceEntities = {}
end

-- ---------------------------------------------------------------------------
-- Moves
-- ---------------------------------------------------------------------------

local function MoveActive(dx, dy)
	if Active == nil then
		return false
	end

	local cells = CellsOf(Active.shape)
	if Collides(Active.column + dx, Active.row + dy, cells) then
		return false
	end

	Active.column = Active.column + dx
	Active.row = Active.row + dy
	SyncPieceEntities()
	return true
end

local function RotateActive()
	if Active == nil then
		return false
	end

	local rotated = RotateClockwise(Active.shape)
	local cells = CellsOf(rotated)

	-- Wall kicks: rotate in place first, then nudge outwards. Without them a
	-- piece against a wall simply refuses to turn.
	for _, offset in ipairs({ 0, -1, 1, -2, 2 }) do
		if not Collides(Active.column + offset, Active.row, cells) then
			Active.shape = rotated
			Active.column = Active.column + offset
			SyncPieceEntities()
			return true
		end
	end

	return false
end

-- ---------------------------------------------------------------------------
-- Scoring and clearing
-- ---------------------------------------------------------------------------

local function CountFullRows(grid)
	local count = 0
	for row = 1, BoardHeight do
		local full = true
		for column = 1, BoardWidth do
			if grid[row][column] == 0 then
				full = false
				break
			end
		end
		if full then
			count = count + 1
		end
	end
	return count
end

-- Removes every full row, destroys the entities that filled it, and shifts
-- everything above down. Row tables are shared on the way down and the vacated
-- top row gets a fresh one, so no aliasing survives.
local function ClearLines()
	local cleared = 0
	local row = 1

	while row <= BoardHeight do
		local full = true
		for column = 1, BoardWidth do
			if Grid[row][column] == 0 then
				full = false
				break
			end
		end

		if full then
			cleared = cleared + 1

			for column = 1, BoardWidth do
				local entity = CellEntities[row][column]
				if entity ~= nil and entity:IsValid() then
					DestroyEntity(entity)
				end
				CellEntities[row][column] = nil
			end

			for above = row, BoardHeight - 1 do
				Grid[above] = Grid[above + 1]
				CellEntities[above] = CellEntities[above + 1]
			end

			Grid[BoardHeight] = NewRow()
			CellEntities[BoardHeight] = {}
		else
			row = row + 1
		end
	end

	return cleared
end

-- ---------------------------------------------------------------------------
-- The game
-- ---------------------------------------------------------------------------

local function DropInterval()
	local interval = BaseDropInterval * (0.85 ^ (State.level - 1))
	return interval < MinDropInterval and MinDropInterval or interval
end

-- Forward declaration: SpawnPiece plans an autoplay move, and ChooseMove is
-- defined further down alongside the rest of the heuristic. Without this the
-- call inside SpawnPiece would resolve to a nil global.
local ChooseMove

local function SpawnPiece()
	local kind = PickPieceKind()
	local shape = Shapes[kind]
	local color = Palette[kind]

	-- Centre the piece: a 4-wide I starts at column 3, a 2-wide O at column 4.
	local size = #shape
	local column = math.floor((BoardWidth - size) * 0.5)

	if Collides(column, SpawnRow, CellsOf(shape)) then
		State.gameOver = true
		return false
	end

	Active = { kind = kind, shape = shape, column = column, row = SpawnRow }
	State.pieces = State.pieces + 1

	PieceEntities = {}
	local cells = CellsOf(shape)
	for index = 1, 4 do
		local cell = cells[index]
		local entity = MakeCell("Piece" .. tostring(index), color)
		if cell ~= nil then
			PlaceEntity(entity, column + cell[1], SpawnRow + cell[2])
		end
		PieceEntities[#PieceEntities + 1] = entity
	end

	DropTimer = 0.0

	-- Plan the autoplay move before the first gravity step, so the piece falls
	-- toward its target column rather than being snapped there.
	if AutoPlay and not PlayerControlled then
		ChooseMove()
	end

	return true
end

-- Writes the active piece into the board, scores the clears and spawns the
-- next piece.
local function LockPiece()
	if Active == nil then
		return
	end

	local cells = CellsOf(Active.shape)
	for _, cell in ipairs(cells) do
		local x = Active.column + cell[1]
		local y = Active.row + cell[2]
		if y >= 0 and y < BoardHeight and x >= 0 and x < BoardWidth then
			Grid[y + 1][x + 1] = 1

			local entity = MakeCell("Cell", Palette[Active.kind])
			PlaceEntity(entity, x, y)
			CellEntities[y + 1][x + 1] = entity
		end
	end

	local cleared = ClearLines()
	if cleared > 0 then
		State.lines = State.lines + cleared
		local scoreIndex = cleared + 1
		State.score = State.score + (LineScores[scoreIndex] or LineScores[#LineScores]) * State.level
		State.level = 1 + math.floor(State.lines / RowsPerLevel)
	end

	DestroyPieceEntities()
	Active = nil
	SpawnPiece()
end

-- Falls one row, or locks if it cannot.
local function StepDown()
	if Active == nil then
		return
	end

	if not MoveActive(0, -1) then
		LockPiece()
	end
end

-- Slams the piece to its landing row and locks it.
local function HardDrop()
	if Active == nil then
		return
	end

	local cells = CellsOf(Active.shape)
	local row = LandingRow(Active.column, cells, Active.row)
	if row ~= Active.row then
		Active.row = row
		SyncPieceEntities()
	end

	LockPiece()
end

-- Keyboard control. Returns true when a key was consumed, which resets the
-- gravity timer so a held direction does not also drop the piece.
local function HandleInput()
	local consumed = false

	if IsKeyPressed("left") then
		consumed = MoveActive(-1, 0) or consumed
	end
	if IsKeyPressed("right") then
		consumed = MoveActive(1, 0) or consumed
	end
	if IsKeyPressed("up") or IsKeyPressed("x") then
		consumed = RotateActive() or consumed
	end
	if IsKeyPressed("down") then
		consumed = MoveActive(0, -1) or consumed
	end
	if IsKeyPressed("space") then
		HardDrop()
		consumed = true
	end
	if IsKeyPressed("a") then
		AutoPlay = not AutoPlay
		-- Turning autoplay back on has to clear the takeover flag too, or the
		-- heuristic never runs again for the rest of the game.
		PlayerControlled = not AutoPlay
		return true
	end

	-- The first key pressed hands the game to the player: autoplay stops
	-- replanning from here on.
	if consumed then
		PlayerControlled = true
	end

	return consumed
end

-- ---------------------------------------------------------------------------
-- Autoplay
-- ---------------------------------------------------------------------------
-- A greedy heuristic, not a solver: reward cleared lines, punish a tall and
-- ragged stack. It plays recognisable Tetris, costs a few hundred grid copies
-- per piece, and -- importantly -- keeps the sample watchable with nobody at
-- the keyboard, which is what a headless run needs.

local function EvaluateGrid(grid)
	local heights = {}
	local penalty = 0

	for column = 1, BoardWidth do
		local height = 0
		for row = BoardHeight, 1, -1 do
			if grid[row][column] ~= 0 then
				height = row
				break
			end
		end
		heights[column] = height
		penalty = penalty + height * height
	end

	for column = 1, BoardWidth - 1 do
		penalty = penalty + math.abs(heights[column] - heights[column + 1]) * 2.0
	end

	return -penalty
end

local function CopyGrid()
	local copy = {}
	for row = 1, BoardHeight do
		copy[row] = {}
		for column = 1, BoardWidth do
			copy[row][column] = Grid[row][column]
		end
	end
	return copy
end

-- Stamps a piece onto a grid copy and reports whether every cell stayed inside
-- the well.
local function Stamp(grid, cells, column, row)
	for _, cell in ipairs(cells) do
		local x = column + cell[1]
		local y = row + cell[2]
		if x < 0 or x >= BoardWidth or y < 0 or y >= BoardHeight then
			return false
		end
		grid[y + 1][x + 1] = 1
	end
	return true
end

-- Picks the best (rotation, column) for the active piece and applies it, so the
-- piece then falls under ordinary gravity rather than being snapped into place.
ChooseMove = function()
	local bestShape = nil
	local bestColumn = nil
	local bestRow = nil
	local bestScore = nil

	for rotation = 0, 3 do
		local shape = Shapes[Active.kind]
		for _ = 1, rotation do
			shape = RotateClockwise(shape)
		end

		local cells = CellsOf(shape)
		if not Collides(math.floor((BoardWidth - #shape) * 0.5), SpawnRow, cells) then
			for column = -2, BoardWidth - 1 do
				if not Collides(column, SpawnRow, cells) then
					local row = LandingRow(column, cells, SpawnRow)
					local grid = CopyGrid()
					if Stamp(grid, cells, column, row) then
						local score = EvaluateGrid(grid) + CountFullRows(grid) * 12.0
						if bestScore == nil or score > bestScore then
							bestScore = score
							bestShape = shape
							bestColumn = column
							bestRow = row
						end
					end
				end
			end
		end
	end

	if bestShape == nil then
		return false
	end

	-- Only the rotation and the column are chosen here. The row is left to
	-- gravity: the piece falls from SpawnRow in the chosen column and lands on
	-- exactly bestRow, so the AI's evaluation still holds, but the piece is
	-- carried down rather than teleported.
	Active.shape = bestShape
	Active.column = bestColumn
	SyncPieceEntities()
	return true
end

-- ---------------------------------------------------------------------------
-- Script lifecycle
-- ---------------------------------------------------------------------------

function OnCreate(entity)
	State.score = 0
	State.lines = 0
	State.pieces = 0
	State.level = 1
	State.gameOver = false

	ResetBoard()
	PieceEntities = {}
	DropTimer = 0.0

	AutoPlay = true
	PlayerControlled = false

	SpawnPiece()

	print(string.format("[tetris] OnCreate '%s' %dx%d board, piece #%d is a %s",
	                    entity:GetName(), BoardWidth, BoardHeight, State.pieces,
	                    Active and Active.kind or "?"))
end

function OnUpdate(dt, entity)
	if State.gameOver then
		return
	end

	if not entity:IsValid() then
		return
	end

	-- Human input wins; autoplay only fills the gap, so the same script is both
	-- a playable game and an unattended demo.
	if HandleInput() then
		DropTimer = 0.0
		return
	end

	if Active == nil then
		return
	end

	if IsKeyPressed("space") then
		HardDrop()
		return
	end

	DropTimer = DropTimer + dt
	if DropTimer >= DropInterval() then
		DropTimer = 0.0
		StepDown()
	end
end

function OnDestroy(entity)
	DestroyPieceEntities()

	for row = 1, BoardHeight do
		for column = 1, BoardWidth do
			local cellEntity = CellEntities[row][column]
			if cellEntity ~= nil and cellEntity:IsValid() then
				DestroyEntity(cellEntity)
			end
		end
	end

	-- Published for tests: the name the engine can still resolve at
	-- destruction time.
	State.destroyedName = entity:GetName()

	print(string.format("[tetris] OnDestroy '%s' after %d pieces, %d lines, score %d",
	                    entity:GetName(), State.pieces, State.lines, State.score))
end

-- Published for tests: how many cells the well currently holds. The engine has
-- no notion of a grid, so a test that wants to know whether the rules actually
-- ran has to ask the script.
function TetrisCellCount()
	local count = 0
	for row = 1, BoardHeight do
		for column = 1, BoardWidth do
			if Grid[row][column] ~= 0 then
				count = count + 1
			end
		end
	end
	return count
end