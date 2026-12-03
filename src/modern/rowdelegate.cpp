/*
 *  Media Downloader Modern: presentation layer on top of Media Downloader.
 *  Licensed under GPLv2+, same as the rest of the project.
 */

#include "theme.h"
#include "widgets.h"

#include <QAbstractItemView>
#include <QHash>
#include <QPainter>
#include <QPainterPath>
#include <QRegularExpression>
#include <QStyledItemDelegate>

namespace modern
{
namespace
{
	constexpr int gap       = 8 ; // space between cards
	constexpr int padding   = 14 ;
	constexpr int barHeight = 5 ;
	constexpr int maxLines  = 7 ;

	struct Row
	{
		QString title ;
		QStringList details ;
		double percent = -1 ;
	} ;

	Row parse( const QString& text,const QString& title )
	{
		static const QRegularExpression percent( "(\\d{1,3}(?:\\.\\d+)?)\\s*%" ) ;

		Row r ;

		r.title = title ;

		const auto lines = text.split( '\n' ) ;

		for( const auto& it : lines ){

			auto line = it.trimmed() ;

			if( line.isEmpty() || line == title ){

				continue ;
			}

			// A percent sign in a title is not a progress report
			auto m = percent.match( line ) ;

			if( m.hasMatch() ){

				r.percent = qBound( 0.0,m.captured( 1 ).toDouble(),100.0 ) ;
			}

			r.details.append( line ) ;
		}

		if( r.title.isEmpty() && !r.details.isEmpty() ){

			r.title = r.details.takeLast() ;
		}

		return r ;
	}

	class RowDelegate : public QStyledItemDelegate
	{
	public:
		using QStyledItemDelegate::QStyledItemDelegate ;

		QSize sizeHint( const QStyleOptionViewItem& o,const QModelIndex& index ) const override
		{
			auto r = parse( index.data().toString(),index.data( TitleRole ).toString() ) ;

			auto lines = qMin( maxLines,static_cast< int >( r.details.size() ) ) ;

			auto h = QFontMetrics( this->titleFont( o.font ) ).height() + 4 ;

			h += lines * ( QFontMetrics( o.font ).height() + 3 ) ;

			h += 2 * padding + gap + barHeight + 5 ;

			auto hint = index.data( Qt::SizeHintRole ).toSize().height() ;

			return { 100,qMax( qMax( 100,hint ),h ) } ;
		}
		void paint( QPainter * p,const QStyleOptionViewItem& o,const QModelIndex& index ) const override
		{
			const auto& t = tokens() ;

			auto selected = this->isSelected( o,index ) ;

			auto rect = QRectF( o.rect ).adjusted( 0.5,gap / 2.0,-0.5,-gap / 2.0 ) ;

			p->save() ;

			p->setRenderHint( QPainter::Antialiasing ) ;

			// One card over both columns: draw it wider than the cell and clip
			auto card  = rect ;
			auto first = index.column() == 0 ;

			if( ( o.direction == Qt::LeftToRight ) == first ){

				card.setRight( card.right() + 40 ) ;
			}else{
				card.setLeft( card.left() - 40 ) ;
			}

			p->setClipRect( o.rect ) ;

			// Covers the selection the view painted into the gap between cards
			p->fillRect( o.rect,t.window ) ;

			p->setPen( QPen( selected ? t.accent : t.border,1 ) ) ;
			p->setBrush( selected ? t.field : t.surface ) ;
			p->drawRoundedRect( card,12,12 ) ;

			if( !first ){

				this->paintText( p,o,index,rect ) ;
			}

			p->restore() ;
		}
	private:
		QFont titleFont( QFont f ) const
		{
			f.setPointSizeF( f.pointSizeF() + 0.75 ) ;
			f.setWeight( QFont::DemiBold ) ;

			return f ;
		}
		bool isSelected( const QStyleOptionViewItem& o,const QModelIndex& index ) const
		{
			auto view = qobject_cast< const QAbstractItemView * >( o.widget ) ;

			return view && view->selectionModel() && view->selectionModel()->isSelected( index.sibling( index.row(),1 ) ) ;
		}
		void paintText( QPainter * p,const QStyleOptionViewItem& o,const QModelIndex& index,const QRectF& rect ) const
		{
			const auto& t = tokens() ;

			auto state = index.data( StateRole ).toString() ;
			auto r     = parse( index.data().toString(),index.data( TitleRole ).toString() ) ;

			auto running = state == "Running" ;
			auto ok      = state == "FinishedWithSuccess" ;
			auto failed  = state == "FinishedWithError" ;
			auto stopped = state == "FinishedCancelled" ;
			auto ltr     = o.direction == Qt::LeftToRight ;

			auto inner = rect.adjusted( padding,padding,-padding,-padding ) ;

			if( ok || failed || stopped || running ){

				auto name  = ok ? "circle-check" : failed ? "circle-alert" : stopped ? "circle-x" : "download" ;
				auto color = ok ? t.success : failed ? t.danger : stopped ? t.muted : t.accent ;

				p->drawPixmap( QPointF( ltr ? inner.right() - 18 : inner.left(),inner.top() ),this->cached( name,color ) ) ;

				inner.adjust( ltr ? 0 : 28,0,ltr ? -28 : 0,0 ) ;
			}

			auto align = Qt::AlignVCenter | QStyle::visualAlignment( o.direction,Qt::AlignLeft ) ;

			auto y = inner.top() ;

			auto draw = [ & ]( const QFontMetricsF& m,const QString& text,qreal extra ){

				QRectF line( inner.left(),y,inner.width(),m.height() ) ;

				p->drawText( line,static_cast< int >( align ),m.elidedText( text,Qt::ElideRight,inner.width() ) ) ;

				y += m.height() + extra ;
			} ;

			auto font = this->titleFont( o.font ) ;

			p->setFont( font ) ;
			p->setPen( t.text ) ;

			draw( QFontMetricsF( font ),r.title,4 ) ;

			p->setFont( o.font ) ;
			p->setPen( failed ? t.danger : t.muted ) ;

			QFontMetricsF small( o.font ) ;

			// The newest information is at the end
			auto skip = qMax( 0,static_cast< int >( r.details.size() ) - maxLines ) ;

			for( int i = skip ; i < r.details.size() ; i++ ){

				draw( small,r.details[ i ],3 ) ;
			}

			if( running ){

				QRectF full( inner.left(),rect.bottom() - padding + 1,inner.width(),barHeight ) ;

				p->setPen( Qt::NoPen ) ;
				p->setBrush( t.hover ) ;
				p->drawRoundedRect( full,2.5,2.5 ) ;

				if( r.percent > 0 ){

					auto done = full ;

					done.setWidth( qMax( 5.0,full.width() * r.percent / 100 ) ) ;

					if( !ltr ){

						done.moveRight( full.right() ) ;
					}

					p->setBrush( t.accent ) ;
					p->drawRoundedRect( done,2.5,2.5 ) ;
				}
			}
		}
		const QPixmap& cached( const QString& name,const QColor& color ) const
		{
			auto& m = m_icons[ name ] ;

			if( m.isNull() ){

				m = pixmap( name,color,18 ) ;
			}

			return m ;
		}
		mutable QHash< QString,QPixmap > m_icons ;
	} ;
}

void installRowDelegate( QTableWidget * t )
{
	t->setProperty( "modern","cards" ) ;
	t->setItemDelegate( new RowDelegate( t ) ) ;

	t->horizontalHeader()->hide() ;
	t->verticalHeader()->setMinimumSectionSize( 60 ) ;
	t->setWordWrap( false ) ;
	t->setHorizontalScrollBarPolicy( Qt::ScrollBarAlwaysOff ) ;

	// A state change repaints only its own cell, the card covers both
	QObject::connect( t,&QTableWidget::itemSelectionChanged,t,[ t ](){ t->viewport()->update() ; } ) ;
}

QPixmap placeholder( const QString& iconName,int width,int height,const QColor& color )
{
	auto scale = qApp ? qMax( 1.0,qApp->devicePixelRatio() ) : 1.0 ;

	QPixmap m( QSize( qRound( width * scale ),qRound( height * scale ) ) ) ;

	m.setDevicePixelRatio( scale ) ;
	m.fill( Qt::transparent ) ;

	QPainter p( &m ) ;

	p.setRenderHint( QPainter::Antialiasing ) ;
	p.setPen( Qt::NoPen ) ;
	p.setBrush( tokens().hover ) ;
	p.drawRoundedRect( QRectF( 0,0,width,height ),8,8 ) ;

	auto size = qMin( 28,height / 2 ) ;

	p.drawPixmap( ( width - size ) / 2,( height - size ) / 2,pixmap( iconName,color,size ) ) ;

	return m ;
}

QPixmap coverThumbnail( const QPixmap& e,int width,int height )
{
	if( e.isNull() ){

		return e ;
	}

	auto scale = qApp ? qMax( 1.0,qApp->devicePixelRatio() ) : 1.0 ;

	QSize size( qRound( width * scale ),qRound( height * scale ) ) ;

	auto m = e.scaled( size,Qt::KeepAspectRatioByExpanding,Qt::SmoothTransformation ) ;

	m = m.copy( ( m.width() - size.width() ) / 2,( m.height() - size.height() ) / 2,size.width(),size.height() ) ;

	m.setDevicePixelRatio( scale ) ;

	return m ;
}

QPixmap roundedThumbnail( const QPixmap& e )
{
	if( e.isNull() ){

		return e ;
	}

	QPixmap m( e.size() ) ;

	m.setDevicePixelRatio( e.devicePixelRatio() ) ;
	m.fill( Qt::transparent ) ;

	QPainter p( &m ) ;

	p.setRenderHint( QPainter::Antialiasing ) ;

	QPainterPath path ;

	path.addRoundedRect( QRectF( QPointF(),QSizeF( e.size() ) / e.devicePixelRatio() ),8,8 ) ;

	p.setClipPath( path ) ;
	p.drawPixmap( 0,0,e ) ;

	return m ;
}
}
