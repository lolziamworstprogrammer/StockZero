from kivy.app import App
from kivy.clock import Clock
from kivy.core.window import Window
from kivy.metrics import dp
from kivy.uix.boxlayout import BoxLayout
from kivy.uix.button import Button
from kivy.uix.gridlayout import GridLayout
from kivy.uix.label import Label
from kivy.uix.popup import Popup
from kivy.uix.spinner import Spinner
import chess

from engine_adapter import StockZeroUCI


LIGHT = (0.91, 0.86, 0.76, 1)
DARK = (0.42, 0.31, 0.25, 1)
SELECTED = (0.25, 0.58, 0.36, 1)
TARGET = (0.70, 0.78, 0.45, 1)
PIECES = {
    "P": "♙", "N": "♘", "B": "♗", "R": "♖", "Q": "♕", "K": "♔",
    "p": "♟", "n": "♞", "b": "♝", "r": "♜", "q": "♛", "k": "♚",
}


class ChessScreen(BoxLayout):
    def __init__(self, **kwargs):
        super().__init__(orientation="vertical", padding=dp(10), spacing=dp(8), **kwargs)
        self.board = chess.Board()
        self.selected = None
        self.engine = StockZeroUCI()
        self.engine_side = chess.BLACK

        Window.clearcolor = (0.075, 0.085, 0.105, 1)

        header = BoxLayout(size_hint_y=None, height=dp(44), spacing=dp(8))
        self.status = Label(text="White to move", color=(1, 1, 1, 1), bold=True)
        header.add_widget(self.status)
        new_game = Button(text="New game", size_hint_x=None, width=dp(105))
        new_game.bind(on_release=lambda *_: self.new_game())
        header.add_widget(new_game)
        self.add_widget(header)

        self.board_grid = GridLayout(cols=8, spacing=dp(1), size_hint=(1, 1))
        self.squares = {}
        for rank in range(7, -1, -1):
            for file_index in range(8):
                square = chess.square(file_index, rank)
                button = Button(
                    text="", font_size="30sp", bold=True,
                    background_normal="", background_down="",
                    color=(0.08, 0.08, 0.08, 1),
                )
                button.bind(on_release=lambda _btn, sq=square: self.tap_square(sq))
                self.squares[square] = button
                self.board_grid.add_widget(button)
        self.add_widget(self.board_grid)

        footer = BoxLayout(size_hint_y=None, height=dp(48), spacing=dp(8))
        self.mode = Spinner(text="Play vs StockZero", values=("Play vs StockZero", "Two players"),
                            size_hint_x=0.62)
        footer.add_widget(self.mode)
        undo = Button(text="Undo")
        undo.bind(on_release=lambda *_: self.undo())
        footer.add_widget(undo)
        self.add_widget(footer)

        self.draw_board()

    def show_message(self, message):
        Popup(title="StockZero", content=Label(text=message),
              size_hint=(0.85, 0.3)).open()

    def new_game(self):
        self.board.reset()
        self.selected = None
        self.draw_board()

    def undo(self):
        if self.board.move_stack:
            self.board.pop()
            if self.mode.text == "Play vs StockZero" and self.board.move_stack:
                self.board.pop()
            self.selected = None
            self.draw_board()

    def tap_square(self, square):
        if self.board.is_game_over():
            return
        if self.mode.text == "Play vs StockZero" and self.board.turn == self.engine_side:
            return

        piece = self.board.piece_at(square)
        if self.selected is not None:
            candidate = next((m for m in self.board.legal_moves
                              if m.from_square == self.selected and m.to_square == square), None)
            if candidate:
                if self.board.piece_at(self.selected) and self.board.piece_at(self.selected).piece_type == chess.PAWN:
                    if chess.square_rank(square) in (0, 7):
                        candidate.promotion = chess.QUEEN
                self.board.push(candidate)
                self.selected = None
                self.draw_board()
                if self.mode.text == "Play vs StockZero" and not self.board.is_game_over():
                    Clock.schedule_once(self.engine_turn, 0.15)
                return

        if piece and piece.color == self.board.turn:
            self.selected = square
        else:
            self.selected = None
        self.draw_board()

    def engine_turn(self, _dt):
        if self.board.is_game_over() or self.board.turn != self.engine_side:
            return
        try:
            move = self.engine.best_move(self.board.fen(), depth=8)
            if move is None or move not in self.board.legal_moves:
                raise RuntimeError("Engine returned no legal move.")
            self.board.push(move)
        except Exception as exc:
            self.show_message("StockZero engine isn't connected yet.\n" + str(exc))
        self.draw_board()

    def draw_board(self):
        legal_targets = set()
        if self.selected is not None:
            legal_targets = {m.to_square for m in self.board.legal_moves
                             if m.from_square == self.selected}

        for square, button in self.squares.items():
            file_index = chess.square_file(square)
            rank = chess.square_rank(square)
            piece = self.board.piece_at(square)
            button.text = PIECES[piece.symbol()] if piece else ""
            base = LIGHT if (file_index + rank) % 2 == 0 else DARK
            if square == self.selected:
                base = SELECTED
            elif square in legal_targets:
                base = TARGET
            button.background_color = base
            if piece:
                button.color = (0.96, 0.96, 0.96, 1) if piece.color == chess.BLACK else (0.08, 0.08, 0.08, 1)

        if self.board.is_checkmate():
            self.status.text = "Checkmate"
        elif self.board.is_stalemate():
            self.status.text = "Draw by stalemate"
        elif self.board.is_check():
            self.status.text = ("White" if self.board.turn else "Black") + " is in check"
        elif self.board.is_game_over():
            self.status.text = "Game drawn"
        else:
            self.status.text = ("White" if self.board.turn else "Black") + " to move"


class StockZeroApp(App):
    def build(self):
        self.title = "StockZero"
        return ChessScreen()


if __name__ == "__main__":
    StockZeroApp().run()
