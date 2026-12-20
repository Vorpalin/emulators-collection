"""Run the PortalByte MCP server over stdio."""

from portalbyte_mcp.server import mcp


def main() -> None:
    """Start the MCP server using the stdio transport."""

    mcp.run(transport="stdio")


if __name__ == "__main__":
    main()
