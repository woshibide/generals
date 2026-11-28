<?xml version="1.0"?>
<!-- Keep the dependency's font discovery and matching rules. Only the user cache is writable. -->
<xsl:stylesheet version="1.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform">
  <xsl:output method="xml" doctype-system="urn:fontconfig:fonts.dtd"/>
  <xsl:template match="@*|node()">
    <xsl:copy>
      <xsl:apply-templates select="@*|node()"/>
    </xsl:copy>
  </xsl:template>
  <xsl:template match="fontconfig">
    <xsl:copy>
      <xsl:apply-templates select="@*"/>
      <cachedir prefix="xdg">fontconfig</cachedir>
      <xsl:apply-templates select="node()[not(self::cachedir)]"/>
    </xsl:copy>
  </xsl:template>
</xsl:stylesheet>
