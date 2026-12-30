using System;
using Microsoft.EntityFrameworkCore.Migrations;

#nullable disable

namespace LinCPC.Web.Data.Migrations
{
    /// <inheritdoc />
    public partial class Chess : Migration
    {
        /// <inheritdoc />
        protected override void Up(MigrationBuilder migrationBuilder)
        {
            migrationBuilder.CreateTable(
                name: "ChessGames",
                columns: table => new
                {
                    Id = table.Column<int>(type: "INTEGER", nullable: false)
                        .Annotation("Sqlite:Autoincrement", true),
                    WhiteId = table.Column<string>(type: "TEXT", nullable: true),
                    BlackId = table.Column<string>(type: "TEXT", nullable: true),
                    For = table.Column<string>(type: "TEXT", maxLength: 32, nullable: true),
                    State = table.Column<string>(type: "TEXT", maxLength: 8, nullable: false),
                    Moves = table.Column<string>(type: "TEXT", maxLength: 1400, nullable: false),
                    Plies = table.Column<int>(type: "INTEGER", nullable: false),
                    DrawBy = table.Column<string>(type: "TEXT", nullable: true),
                    Version = table.Column<int>(type: "INTEGER", nullable: false),
                    WhiteKey = table.Column<string>(type: "TEXT", maxLength: 16, nullable: false),
                    BlackKey = table.Column<string>(type: "TEXT", maxLength: 16, nullable: false),
                    Created = table.Column<DateTime>(type: "TEXT", nullable: false),
                    Changed = table.Column<DateTime>(type: "TEXT", nullable: false)
                },
                constraints: table =>
                {
                    table.PrimaryKey("PK_ChessGames", x => x.Id);
                    table.ForeignKey(
                        name: "FK_ChessGames_AspNetUsers_BlackId",
                        column: x => x.BlackId,
                        principalTable: "AspNetUsers",
                        principalColumn: "Id",
                        onDelete: ReferentialAction.Cascade);
                    table.ForeignKey(
                        name: "FK_ChessGames_AspNetUsers_WhiteId",
                        column: x => x.WhiteId,
                        principalTable: "AspNetUsers",
                        principalColumn: "Id",
                        onDelete: ReferentialAction.Cascade);
                });

            migrationBuilder.CreateIndex(
                name: "IX_ChessGames_BlackId",
                table: "ChessGames",
                column: "BlackId");

            migrationBuilder.CreateIndex(
                name: "IX_ChessGames_State",
                table: "ChessGames",
                column: "State");

            migrationBuilder.CreateIndex(
                name: "IX_ChessGames_WhiteId",
                table: "ChessGames",
                column: "WhiteId");
        }

        /// <inheritdoc />
        protected override void Down(MigrationBuilder migrationBuilder)
        {
            migrationBuilder.DropTable(
                name: "ChessGames");
        }
    }
}
